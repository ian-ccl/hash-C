module api {
    fn templates:test() int;
}

@template pair : T U <typeonly>
cstruct concat(Pair, $T, $U) {
    $T first;
    $U second;
};
@templateend

@implement pair int uint

@template make_pair : T U <typeonly>
fn concat_with(_ , make_pair , $T, $U)($T a, $U b) concat(Pair, $T, $U) {
    return make concat(Pair, $T, $U) {a, b};
}
@templateend

@implement make_pair int uint


fn templates:test() int {
    Pair:int:uint p = make_pair_int_uint(10, 20);

    return p.first;
}

