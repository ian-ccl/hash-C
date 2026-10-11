#include "std.tmp.hpp"
#include <cstdio>0
static void print_i(ptrdiff_t x) {
    printf("%td", x);
}

static void print_p(hc::ptr<void> p) {
    printf("%p", p.cptr);
}

static void print_u(size_t x) {
    printf("%zu", x);
}

static void print_f(double x) {
    printf("%f", x);
}

static void print_s(hc::slice<char> s) {
    printf("%.*s", (int)s.size, s.ptr.cptr);
}

static void print_c(char c) {
    putchar((unsigned char)c);
}

static void print_ub(hc::ubyte x) {
    printf("%u", (unsigned)(unsigned char)x);
}

static void print_ib(hc::ibyte x) {
    printf("%d", (int)(signed char)x);
}

static void print_b(bool b) {
    puts(b ? "true" : "false");
}

void printdef(const char* fmt, va_list ap) {
    for (size_t i = 0; fmt[i] != '\0'; ++i) {
        if (fmt[i] != '%') {
            putchar((unsigned char)fmt[i]);
            continue;
        }

        ++i;

        switch (fmt[i]) {
            case 'i':
                print_i(va_arg(ap, ptrdiff_t));
                break;

            case 'u':
                print_u(va_arg(ap, size_t));
                break;

            case 'f':
                print_f(va_arg(ap, double));
                break;

            case 's':
                print_s(va_arg(ap, hc::slice<char>));
                break;

            case 'c':
                print_c((char)va_arg(ap, int));
                break;

            case 'b':
                if (fmt[i+1] == 'i') {
                    print_ib(va_arg(ap, hc::ibyte));
                    i++;
                    break;
                } else if (fmt[i+1] == 'u') {
                    print_ub(va_arg(ap, hc::ubyte));
                    i++;
                    break;
                }
                print_b(static_cast<bool>(va_arg(ap, int)));
                break;
            case 'p':
                print_p(va_arg(ap, hc::ptr<void>));
                break;
            case '%':
            default:
                putchar('%');
                break;
        }
    }
}

extern "C" void _I3std6printf(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);

    printdef(fmt, ap);

    va_end(ap);
}

extern "C" void _I3std8printfln(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);

    printdef(fmt, ap);
    print_c('\n');
    va_end(ap);
}

extern "C" void _I3std6readln(hc::slice<char> buf, hc::ptr<hc::ptrdiff_t> errcode) {
    size_t capacity = 16;
    size_t length = 0;

    buf.ptr = (char*)malloc(capacity);
    if (! buf.ptr) {
        *errcode = 1;
        return;
    }
    
    int c;

    while ((c = getchar()) != '\n' && c != EOF) {
        if (length + 1 >= capacity) {
            capacity *= 2;

            char *new_buffer = (char*)realloc(buf.ptr, capacity);
            if (!new_buffer) {
                free(buf.ptr);
                *errcode = 1;
                buf.ptr = nullptr;
                return;
            }

            buf.ptr = new_buffer;
        }

        buf.ptr[length++] = (char)c;
    }

    buf.ptr[length] = '\0';

    *errcode = 0;
}

extern "C" hc::ptr<void> _I3std5alloc(size_t size) {
    return malloc(size);
}

extern "C" hc::slice<void> _I3std5alloc4list(size_t elemsize, size_t elems) {
    void* p = malloc(elemsize*elems);
    return {p, elems};
}

extern "C" void _I3std4free(hc::ptr<void> p) {
    free(p.cptr);
}

extern "C" void _I3std4free4list(hc::slice<void> p) {
    free(p.ptr);
}
extern "C" void _I3std4exit(hc::ptrdiff_t x) {
    throw (int)x;
}

extern "C" void _I3std4exit5total(hc::ptrdiff_t x) {
    exit((int)x);
}

hc::atomic<int> error;

extern "C" int _I3std5error() {
    return error.b931e96c9f3b0209ddb0ab178a28aea7bba0c39966d5a3c2d1e3be7abf667c26.exchange(0);
}
extern "C" void _I3std5error3set(int x) {
    error = x;
}