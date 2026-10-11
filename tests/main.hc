@import math
@import structs
@import templates
@import defer
@import cpp
@import types
@import lits
@import sugar
@import send
@import iter
@import range
@import variadic
@import embed
@import function_value

fn grater(int a, int b) bool {
    return a > b;
}

fn main(char[][] args) void {
    std:printf("math: %i\n", math:add(10, 20));
    std:printf("mul: %i\n", math:mul(6, 7));

    std:printf("structs: %i\n", structs:test());

    std:printf("templates: %i\n", templates:test());

    std:printf("defer: %i\n", _defer:test());


    std:printf("cpp: %i\n", cpp:test());

    std:printf("types: %i\n", types:test(7));

    std:printf("literals: %u\n", literals:test());

    std:printf("sugar: %i\n", sugar:test());

    if (true) {

    } else {

    }

    if (false) {

    } else if (true) {

    } else {}

    std:printf("send: %u\n", _send:test());

    uint[10] arr;
    for (int i = 0; i < arr.size; i++) {
        arr[i] = i*i*i * 2 + 4;
    }

    std:printf("iter: %u\n", _iter:test(arr));

    std:printf("range: %i\n", _range:test());

    int first = 10;
    int second = 20;
    int third = 30;
    std:printf("variadic: %i\n", variadic:test(3, first, second, third));
    std:printf("embed: %i\n", embed:test());

    std:printf("fn_value: %b\n", function_value:apply(grater, 40, 20));
}