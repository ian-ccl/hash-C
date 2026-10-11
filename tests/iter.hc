module api {
    fn _iter:test(uint[] args) uint;
}

fn _iter:make_values() uint[3] {
    return array uint[7, 8, 9];
}

fn _iter:test(uint[] args) uint {
    uint res = 0;
    uint[2] literal_values = array uint[2, 3];
    res += literal_values[0];
    iter (args on uint[*] arg) {
        res += *(arg.ptr);
        std:printfln("index: %u, val: %i", arg.idx, *(arg.ptr));
    }
    iter (array uint[1, 2, 3] on uint[*] literal_arg) {
        res += *literal_arg.ptr;
    }
    iter (_iter:make_values() on uint[*] call_arg) {
        res += *call_arg.ptr;
    }
    return res;
}