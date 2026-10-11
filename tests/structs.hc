module api {
    cstruct Point {
        int x;
        int y;
    };

    fn structs:test() int;
}

struct Secret { //non copyable
    int value;
};

enum A {
    A:b
};

fn structs:test() int {
    Point a = make Point{1, 2};
    Point b = a;

    return b.x + b.y;
}