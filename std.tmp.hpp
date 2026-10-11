#ifndef STD_______hc
#define STD_______hc
#include <cinttypes>
#include <cstdarg>
#include <cstddef>
#include <type_traits>
#include <cstring>
#include <iostream>
#include <atomic>
#include <utility>
#include <functional>
namespace hc {
    using std::size_t, std::ptrdiff_t, std::intmax_t, std::uintmax_t, std::function;

    template <typename T>
    struct constant_struct {
        using type = T const;
    };
    template <typename T>
    struct constant_struct<T const> {
        using type = T const;
    };

    template <typename T>
    using constant = typename constant_struct<T>::type;

    enum class impl {
        null,
        shared,
        unique
    };

    template <typename T, impl I = impl::null>
    struct ptr;

    template <typename T>
    struct ptr<T, impl::null> {
        T* cptr;

        T& operator[](size_t i) {
            return cptr[i];
        }

        const T& operator[](size_t i) const {
            return cptr[i];
        }

        ptr(T* const &p) : cptr(p) {}

        ptr& operator=(const ptr&) = default;
        ptr& operator=(ptr&&) = default;
        ptr(const ptr&) = default;
        ptr(ptr&&) = default;

        bool operator==(const ptr& other) const {
            return this->cptr == other.cptr;
        }
        bool operator!=(const ptr& other) const {
            return this->cptr != other.cptr;
        }

        T& operator*() const {
            return *cptr;
        }
        T* operator->() const {
            return cptr;
        }

        operator ptr<void>() const;
        operator void*() const {
            return static_cast<void*>(cptr);
        }

        operator T*() const {
            return cptr;
        }
        operator hc::ptr<hc::constant<T>>() const {
            return {cptr};
        }

        operator bool() const {
            return cptr != nullptr;
        }
    };

    template <typename Type>
    struct ptr<Type, impl::unique> {
        using T = std::remove_all_extents_t<Type>;
        static constexpr bool is_array = std::is_array_v<Type>;
        T* cptr;
        ~ptr() {
            if constexpr (is_array) {
                delete[] cptr;
            } else {
                delete cptr;
            }
        }

        T& operator[](size_t i) {
            return cptr[i];
        }

        const T& operator[](size_t i) const {
            return cptr[i];
        }

        ptr(T* const &p) : cptr(p) {}

        ptr& operator=(const ptr&) = delete;
        ptr& operator=(ptr&& other) {
            if (this != &other) {
                if constexpr (is_array) {
                    delete[] cptr;
                } else {
                    delete cptr;
                }
                cptr = other.cptr;
                other.cptr = nullptr;
            }
            return *this;
        }
        ptr(const ptr&) = delete;
        ptr(ptr&&) = default;

        bool operator==(const ptr& other) const {
            return this->cptr == other.cptr;
        }

        T& operator*() const {
            return *cptr;
        }
        T* operator->() const {
            return cptr;
        }

        operator T*() const {
            return cptr;
        }

        operator bool() const {
            return cptr != nullptr;
        }
    };
    template <typename Type>
    struct ptr<Type, impl::shared> {
        using T = std::remove_all_extents_t<Type>;
        static constexpr bool is_array = std::is_array_v<Type>;
        T* cptr;
        int* ref_count;
        T& operator[](size_t i) {
            return cptr[i];
        }

        void release() {
            if (ref_count) {
                (*ref_count)--;
                if (*ref_count == 0) {
                    if constexpr (std::is_array_v<T>) {
                        delete[] cptr;
                    } else {
                        delete cptr;
                    }
                    delete ref_count;
                }
            }
        }

        ~ptr() {
            release();
        }

        const T& operator[](size_t i) const {
            return cptr[i];
        }

        ptr(T* const &p) : cptr(p), ref_count(new int(1)) {}

        ptr& operator=(const ptr& other) {
            if (this != &other) {
                release();
                cptr = other.cptr;
                ref_count = other.ref_count;
                if (ref_count) {
                    (*ref_count)++;
                }
            }
            return *this;
        }
        ptr& operator=(ptr&& other) {
            if (this != &other) {
                cptr = other.cptr;
                ref_count = other.ref_count;
                other.cptr = nullptr;
                other.ref_count = nullptr;
            }
            return *this;
        }
        ptr(const ptr& other) : cptr(other.cptr), ref_count(other.ref_count) {
            if (ref_count) {
                (*ref_count)++;
            }
        }
        ptr(ptr&& other) : cptr(other.cptr), ref_count(other.ref_count) {
            other.cptr = nullptr;
            other.ref_count = nullptr;
        }

        bool operator==(const ptr& other) const {
            return this->cptr == other.cptr;
        }

        T& operator*() const {
            return *cptr;
        }
        T* operator->() const {
            return cptr;
        }

        operator T*() const {
            return cptr;
        }

        operator bool() const {
            return cptr != nullptr;
        }
    };
    template <>
    struct ptr<void, impl::null> {
        void* cptr;
        template <typename Type>
        ptr(Type* const &p) : cptr((void*)p) {}

        ptr& operator=(const ptr&) = default;
        ptr& operator=(ptr&&) = default;
        ptr(const ptr&) = default;
        ptr(ptr&&) = default;

        template <typename T>
        operator ptr<T>() const {
            return {(T*)cptr};
        }

        operator void*() const {
            return static_cast<void*>(cptr);
        }
    };

    template <typename T>
    ptr<T, impl::null>::operator ptr<void, impl::null>() const {
        return {static_cast<void*>(cptr)};
    }

    template <typename T, size_t N>
    struct array {
        T cdata[N] = {T{}};
        size_t size = N;
        ptrdiff_t step = 1;
        T *ptr = cdata;
        constexpr array() = default;
        constexpr array(T (&arr)[N]) {
            for (size_t i = 0; i < N; ++i)
                cdata[i] = arr[i];
        }

        constexpr array(T val) : cdata({val}) {}

        constexpr array(std::initializer_list<T> list) {
            if ( list.size() != N ) {
                std::cerr << "Error: initializer list size does not match array size." << std::endl;
                throw 1;
            }

            size_t i = 0;
            for (const T& val : list) {
                cdata[i++] = val;
            }
        }

        array& operator=(const array&) = default;
        array(const array&) = default;
        array& operator=(array&&) = default;
        array(array&&) = default;

        T& operator[](size_t i) {
            if (i >= N) {
                std::cerr << "Error: array index out of bounds." << std::endl;
                throw 1;
            }
            return cdata[i];
        }

        const T& operator[](size_t i) const {
            if (i >= N) {
                std::cerr << "Error: array index out of bounds." << std::endl;
                throw 1;
            }
            return cdata[i];
        }

        operator array<hc::constant<T>, N>() const {
            return {cdata};
        }
    };

    template <typename T>
    static inline size_t size(hc::ptr<T> p) {
        return 1;
    }
    template <>
    inline size_t size(hc::ptr<char> p) {
        return strlen(p);
    }
    template <>
    inline size_t size(hc::ptr<const char> p) {
        return strlen(p);
    }

    template <typename T>
    struct slice {
        hc::ptr<T> ptr;
        size_t size;
        ptrdiff_t step = 1;

        template <size_t N>
        slice(hc::array<T, N>& arr) : ptr(arr.cdata), size(N) {}

        slice(hc::ptr<T> p, size_t N) : ptr(p), size(N) {}
        slice(hc::ptr<T> p) : ptr(p), size(size(p)) {}
        slice() : ptr(nullptr), size(0) {}
        slice& operator=(const slice&) = default;
        slice(const slice&) = default;
        slice& operator=(slice&&) = default;
        slice(slice&&) = default;

        const T& operator[](size_t i) const {
            if (i >= size) {
                std::cerr << "Error: array index out of bounds." << std::endl;
                throw 1;
            }
            return ptr[i];
        }

        T& operator[](size_t i) {
            if (i >= size) {
                std::cerr << "Error: array index out of bounds." << std::endl;
                throw 1;
            }
            return ptr[i];
        }

        operator slice<void>() const;

        operator slice<hc::constant<T>>() const {
            return {ptr, size};
        }

        operator T*() const {
            return ptr;
        }

        operator bool() const {
            return size != 0 && ptr != nullptr;
        }
        bool operator!() const {
            return size == 0 || ptr == nullptr;
        }
    };

    template <>
    struct slice<void> {
        hc::ptr<void> ptr;
        size_t size;
        size_t elemsize;
        slice(void* p, size_t N, size_t element_size = 1) : ptr(p), size(N), elemsize(element_size) {}

        operator void*() const {
            return ptr;
        }
        operator bool() const {
            return size != 0 && ptr != nullptr;
        }
        bool operator!() const {
            return size == 0 || ptr == nullptr;
        }
    };
    template <typename T>
    slice<T>::operator slice<void>() const {
        return {static_cast<void*>(ptr), size, sizeof(T)};
    }

    template <typename T>
    struct cursor {
        hc::ptr<T> ptr = nullptr;
        size_t idx = 0;

        cursor(hc::ptr<T> p, size_t i) : ptr(p), idx(i) {}
        cursor(hc::ptr<T> p) : ptr(p), idx(0) {}
        cursor() : ptr(nullptr), idx(0) {}
        cursor& operator=(const cursor&) = default;
        cursor(const cursor&) = default;
        cursor& operator=(cursor&&) = default;
        cursor(cursor&&) = default;
        operator bool() const {
            return ptr != nullptr;
        }
        bool operator!() const {
            return ptr == nullptr;
        }
    };

    #define oper(op) inline __Byte operator op(const __Byte&other) const { return this->val op other.val; }
    #define unoper(op) inline __Byte operator op() const { return op this->val; }
    #define opers() oper(+) oper(-) oper(*) oper(/) oper(%) \
                    oper(&) oper(|) oper(<<) oper(>>) unoper(~) oper(^)
    #define defoper(op) inline __Byte& operator op##=(const __Byte&other) {this->val op##= other.val; return *this;};
    #define defopers() defoper(+) defoper(-) defoper(*) defoper(/) defoper(%) \
                    defoper(&) defoper(|) defoper(<<) defoper(>>) defoper(^)
    template <typename T>
    class __Byte {
        T val;
        public:
            constexpr __Byte() : val{} {}
            constexpr __Byte(const T& value) : val(value) {}
            __Byte(const __Byte& value) = default;
            inline explicit operator T() const {
                return val;
            }
            opers()
            defopers()
            inline explicit operator bool() const {
                return val != 0;
            }
            inline bool operator==(const __Byte& other) const {
                return this->val == other.val;
            }
            inline bool operator!=(const __Byte& other) const {
                return this->val != other.val;
            }
            #if __cplusplus >= 202002L
            inline auto operator<=>(const __Byte& other) const = default;
            #endif
            inline bool operator&&(const __Byte& other) const {
                return this->val && other.val;
            }
            inline bool operator||(const __Byte& other) const {
                return this->val || other.val;
            }
            inline bool operator!() const {
                return !this->val;
            }
    };
    #undef oper
    #undef opers
    #undef unoper
    #undef defoper
    #undef defopers
    using ibyte = __Byte<signed char>;
    using ubyte = __Byte<unsigned char>;

    struct NonCopyable {
        NonCopyable(const NonCopyable&) = delete;
        NonCopyable() {}
    };
    template <typename F>
    struct Defer {
        F func;
        inline Defer(F&& f) : func(f) {}
        inline ~Defer() { func(); }
    };

    struct range {
        hc::ptr<ptrdiff_t[], impl::shared> ptr = nullptr;
        size_t size = 0;
        ptrdiff_t step = 1;

        // 1. Constructor: (end)
        explicit range(size_t end) 
            : ptr(end ? new ptrdiff_t[end] : nullptr), size(end), step(1) {
            for (size_t i = 0; i < size; ++i) {
                ptr[i] = static_cast<ptrdiff_t>(i);
            }
        }

        // 2. Constructor: (start, end)
        range(ptrdiff_t start, ptrdiff_t end) 
            : ptr(end > start ? new ptrdiff_t[end - start] : nullptr), 
            size(end > start ? end - start : 0), 
            step(1) {
            for (size_t i = 0; i < size; ++i) {
                ptr[i] = start + static_cast<ptrdiff_t>(i);
            }
        }

        // 3. Constructor: (start, end, _step)
        range(ptrdiff_t start, ptrdiff_t end, ptrdiff_t _step) : step(_step) {
            if (_step == 0) {
                size = 0;
                ptr = nullptr;
                return;
            }

            bool valid = (_step > 0) ? (end > start) : (start > end);
            if (!valid) {
                size = 0;
                ptr = nullptr;
                return;
            }

            ptrdiff_t diff = (_step > 0) ? (end - start) : (start - end);
            ptrdiff_t abs_step = (_step > 0) ? _step : -_step;
            
            size = static_cast<size_t>((diff + abs_step - 1) / abs_step);
            ptr = new ptrdiff_t[size];

            for (size_t i = 0; i < size; ++i) {
                ptr[i] = start + (static_cast<ptrdiff_t>(i) * _step);
            }
        }

        // Semántica de copia/movimiento segura delegada a impl::shared
        range(const range&) = default;
        range(range&&) noexcept = default;
        range& operator=(const range&) = default;
        range& operator=(range&&) noexcept = default;
        
        // Dejar que impl::shared maneje la liberación automáticamente
        ~range() = default; 
    };

    template<typename T>
    struct atomic {
        static_assert(std::is_trivially_copyable_v<T>);

        std::atomic<T> b931e96c9f3b0209ddb0ab178a28aea7bba0c39966d5a3c2d1e3be7abf667c26;

        atomic() : b931e96c9f3b0209ddb0ab178a28aea7bba0c39966d5a3c2d1e3be7abf667c26(T{}) {}

        atomic(const T& val)
            : b931e96c9f3b0209ddb0ab178a28aea7bba0c39966d5a3c2d1e3be7abf667c26(val) {}

        template<typename... Args>
            requires (
                sizeof...(Args) > 1 &&
                std::is_constructible_v<T, Args...>
            )
        atomic(Args&&... args)
            : b931e96c9f3b0209ddb0ab178a28aea7bba0c39966d5a3c2d1e3be7abf667c26(
                T(std::forward<Args>(args)...)) {}

        atomic(const atomic&) = delete;
        atomic& operator=(const atomic&) = delete;

        atomic& operator=(const T& val) {
            b931e96c9f3b0209ddb0ab178a28aea7bba0c39966d5a3c2d1e3be7abf667c26.store(val);
            return *this;
        }

        operator T() const {
            return b931e96c9f3b0209ddb0ab178a28aea7bba0c39966d5a3c2d1e3be7abf667c26.load();
        }
    };
}
extern "C" void _I3std6printf(const char* fmt, ...);
extern "C" void _I3std8printfln(const char* fmt, ...);
extern "C" void _I3std6readln(hc::slice<char> buf, hc::ptr<hc::ptrdiff_t> errcode);
extern "C" hc::ptr<void> _I3std5alloc(size_t size);
extern "C" hc::slice<void> _I3std5alloc4list(size_t elemsize, size_t elems);
extern "C" void _I3std4free(hc::ptr<void> p);
extern "C" void _I3std4free4list(hc::slice<void> p);
extern "C" void _I3std4exit(hc::ptrdiff_t ptr); // execute defers
extern "C" void _I3std4exit5total(hc::ptrdiff_t ptr); // exit without executing defers
extern "C" int _I3std5error();
extern "C" void _I3std5error3set(int x);

#endif