module api {
    fn types:test(int x) int;
}

typedef Number int;

fn types:test(int x) int {
    Number value = x;
    typeof(x) same_type = x;
    typeof(x + 1) expression_type = x;
    typeof(x++) postfix_type = x;
    int* pointer = &value;
    typeof(*pointer) dereferenced_type = value;

    uint named_size = sizeof(Number);
    uint named_size_without_parentheses = sizeof Number;
    uint inferred_size = sizeof typeof(x);
    uint expression_size = sizeof(typeof(x + 1));
    uint pointer_size = sizeof(int*);
    uint pointer_size_without_parentheses = sizeof int*;
    uint array_size = sizeof(int[3]);
    uint array_size_without_parentheses = sizeof int[3];
    uint constant_size = sizeof(Number!);
    uint constant_size_without_parentheses = sizeof Number!;

    uint named_alignment = alignof(Number);
    uint named_alignment_without_parentheses = alignof Number;
    uint inferred_alignment = alignof typeof(x);
    uint pointer_alignment = alignof(int*);
    uint pointer_alignment_without_parentheses = alignof int*;
    uint constant_alignment = alignof(Number!);
    uint constant_alignment_without_parentheses = alignof Number!;

    if (named_size != named_size_without_parentheses)
        return 1;
    if (named_size != inferred_size)
        return 2;
    if (named_size != expression_size)
        return 3;
    if (pointer_size != pointer_size_without_parentheses)
        return 4;
    if (array_size != array_size_without_parentheses)
        return 5;
    if (constant_size != constant_size_without_parentheses)
        return 6;

    if (named_alignment != named_alignment_without_parentheses)
        return 7;
    if (named_alignment != inferred_alignment)
        return 8;
    if (pointer_alignment != pointer_alignment_without_parentheses)
        return 9;
    if (constant_alignment != constant_alignment_without_parentheses)
        return 10;

    if (same_type != x || expression_type != x || postfix_type != x)
        return 11;
    if (dereferenced_type != x || x != 7)
        return 12;

    return 0;
}