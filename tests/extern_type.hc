@c++
using NativeScalar = unsigned int;

struct NativeHandle {
    int value;
};
@c++end

extern_type Counter NativeScalar;
extern_type Handle NativeHandle;
extern_type Text std::string;
extern_type size_t;

fn extern_type_identity(Counter count, Handle handle, size_t size) Counter {
    return count;
}

fn extern_type_text_identity(Text text) Text {
    return text;
}

fn main(char[][] args) void {
    Counter count;
    Handle handle;
    size_t size;
}
