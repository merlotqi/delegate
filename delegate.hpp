#pragma once

#include <algorithm>
#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <type_traits>
#include <stdexcept>
#include <vector>

template <typename>
class Delegate;

template <typename ReturnType, typename... Args>
class Delegate<ReturnType(Args...)> {
 public:
  using Handle = uint64_t;
  static constexpr Handle InvalidHandle = 0;
  using ErrorHandler = std::function<void(const std::exception_ptr&)>;

 private:
  struct CallbackWrapper {
    Handle handle;
    std::function<ReturnType(Args...)> func;

    const void* boundObject;
    const void* funcPtr;
    size_t funcSize;

    std::function<bool()> isAlive;

    CallbackWrapper(
        Handle h, std::function<ReturnType(Args...)> f, const void* obj = nullptr, const void* fptr = nullptr,
        size_t fsize = 0, std::function<bool()> alive = [] { return true; })
        : handle(h), func(std::move(f)), boundObject(obj), funcPtr(fptr), funcSize(fsize), isAlive(std::move(alive)) {}
  };

  mutable std::mutex mutex_;
  std::vector<CallbackWrapper> callbacks_;
  ErrorHandler errorHandler_;
  inline static std::atomic<Handle> nextHandle_{1};

  Handle generateHandle() { return nextHandle_.fetch_add(1, std::memory_order_relaxed); }

  // Caller must hold mutex_.
  void cleanup_expired() {
    callbacks_.erase(
        std::remove_if(callbacks_.begin(), callbacks_.end(),
                       [](const CallbackWrapper& cw) { return !cw.isAlive(); }),
        callbacks_.end());
  }

  template <typename T, typename M>
  static void get_method_info(M method, const void*& outPtr, size_t& outSize) {
    outPtr = *reinterpret_cast<const void**>(&method);
    outSize = sizeof(method);
  }

 public:
  Delegate() = default;
  ~Delegate() { clear(); }

  template <typename T>
  Handle add(T&& callable) {
    static_assert(std::is_invocable_r_v<ReturnType, T, Args...>, "signature mismatch");
    std::lock_guard<std::mutex> lock(mutex_);
    Handle h = generateHandle();
    callbacks_.emplace_back(h, std::forward<T>(callable));
    return h;
  }

  Handle add(ReturnType (*func)(Args...)) {
    std::lock_guard<std::mutex> lock(mutex_);
    Handle h = generateHandle();
    callbacks_.emplace_back(h, func, nullptr, (const void*)func);
    return h;
  }

  template <typename T>
  Handle add_weak(std::shared_ptr<T> object, ReturnType (T::*method)(Args...)) {
    std::lock_guard<std::mutex> lock(mutex_);
    Handle h = generateHandle();
    const void* fPtr;
    size_t fSize;
    get_method_info<T>(method, fPtr, fSize);

    auto rawObj = object.get();
    std::weak_ptr<T> weakObj = object;
    auto wrapper = [weakObj, method](Args... args) -> ReturnType {
      if (auto pinned = weakObj.lock()) return (pinned.get()->*method)(args...);
      if constexpr (!std::is_void_v<ReturnType>) return ReturnType{};
    };
    callbacks_.emplace_back(h, std::move(wrapper), rawObj, fPtr, fSize, [weakObj] { return !weakObj.expired(); });
    return h;
  }

  template <typename T>
  Handle add(T* object, ReturnType (T::*method)(Args...)) {
    std::lock_guard<std::mutex> lock(mutex_);
    Handle h = generateHandle();
    const void* fPtr;
    size_t fSize;
    get_method_info<T>(method, fPtr, fSize);

    callbacks_.emplace_back(
        h, [object, method](Args... args) -> ReturnType { return (object->*method)(args...); }, object, fPtr, fSize);
    return h;
  }

  bool remove(Handle handle) {
    if (handle == InvalidHandle) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = std::remove_if(callbacks_.begin(), callbacks_.end(),
                             [handle](const CallbackWrapper& cw) { return cw.handle == handle; });
    bool found = (it != callbacks_.end());
    callbacks_.erase(it, callbacks_.end());
    return found;
  }

  bool remove(ReturnType (*func)(Args...)) {
    std::lock_guard<std::mutex> lock(mutex_);
    const void* fPtr = (const void*)func;
    auto it = std::remove_if(callbacks_.begin(), callbacks_.end(),
                             [fPtr](const CallbackWrapper& cw) { return cw.funcPtr == fPtr; });
    bool found = (it != callbacks_.end());
    callbacks_.erase(it, callbacks_.end());
    return found;
  }

  template <typename T>
  bool remove(const T* object, ReturnType (T::*method)(Args...)) {
    if (!object) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    const void* fPtr;
    size_t fSize;
    get_method_info<T>(method, fPtr, fSize);

    auto it = std::remove_if(callbacks_.begin(), callbacks_.end(), [object, fPtr, fSize](const CallbackWrapper& cw) {
      return cw.boundObject == object && cw.funcPtr == fPtr && cw.funcSize == fSize;
    });
    bool found = (it != callbacks_.end());
    callbacks_.erase(it, callbacks_.end());
    return found;
  }

  template <typename T>
  bool remove(std::shared_ptr<T> object, ReturnType (T::*method)(Args...)) {
    return remove(object.get(), method);
  }

  void remove_all_for_object(const void* obj) {
    if (!obj) return;
    std::lock_guard<std::mutex> lock(mutex_);
    callbacks_.erase(std::remove_if(callbacks_.begin(), callbacks_.end(),
                                    [obj](const CallbackWrapper& cw) { return cw.boundObject == obj; }),
                     callbacks_.end());
  }

  void clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    callbacks_.clear();
  }

  template <typename R = ReturnType>
  auto broadcast(Args... args) -> std::conditional_t<std::is_void_v<R>, void, std::vector<R>> {
    std::vector<CallbackWrapper> snapshot;
    ErrorHandler handler;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      callbacks_.erase(
          std::remove_if(callbacks_.begin(), callbacks_.end(), [](const CallbackWrapper& cw) { return !cw.isAlive(); }),
          callbacks_.end());
      snapshot = callbacks_;
      handler = errorHandler_;
    }

    if constexpr (std::is_void_v<R>) {
      for (const auto& cw : snapshot) {
        try {
          if (cw.isAlive()) cw.func(args...);
        } catch (...) {
          if (handler) handler(std::current_exception());
        }
      }
    } else {
      std::vector<R> results;
      results.reserve(snapshot.size());
      for (const auto& cw : snapshot) {
        try {
          if (cw.isAlive())
            results.push_back(cw.func(args...));
          else
            results.push_back(R{});
        } catch (...) {
          if (handler) handler(std::current_exception());
          results.push_back(R{});
        }
      }
      return results;
    }
  }

  auto operator()(Args... args) { return broadcast(std::forward<Args>(args)...); }

  Delegate(const Delegate& other) {
    std::lock_guard<std::mutex> lock(other.mutex_);
    callbacks_ = other.callbacks_;
    errorHandler_ = other.errorHandler_;
  }

  Delegate& operator=(const Delegate& other) {
    if (this != &other) {
      std::scoped_lock lock(mutex_, other.mutex_);
      callbacks_ = other.callbacks_;
      errorHandler_ = other.errorHandler_;
    }
    return *this;
  }

  Delegate(Delegate&& other) noexcept {
    std::lock_guard<std::mutex> lock(other.mutex_);
    callbacks_ = std::move(other.callbacks_);
    errorHandler_ = std::move(other.errorHandler_);
  }

  Delegate& operator=(Delegate&& other) noexcept {
    if (this != &other) {
      std::scoped_lock lock(mutex_, other.mutex_);
      callbacks_ = std::move(other.callbacks_);
      errorHandler_ = std::move(other.errorHandler_);
    }
    return *this;
  }

  size_t size() {
    std::lock_guard<std::mutex> lock(mutex_);
    cleanup_expired();
    return callbacks_.size();
  }
  bool empty() {
    std::lock_guard<std::mutex> lock(mutex_);
    cleanup_expired();
    return callbacks_.empty();
  }

  bool contains(Handle handle) const {
    if (handle == InvalidHandle) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    return std::any_of(callbacks_.begin(), callbacks_.end(),
                       [handle](const CallbackWrapper& cw) { return cw.handle == handle; });
  }

  void set_error_handler(ErrorHandler handler) {
    std::lock_guard<std::mutex> lock(mutex_);
    errorHandler_ = std::move(handler);
  }
};
