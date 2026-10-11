module api {
    fn _range:test() int;
}

fn _range:test() int {
    range r = make range {-10, 10, 2};
    int res = 0;
    iter (r on int[*] c) {
        std:printfln("range -10:10:2 %i", *(c.ptr));
        res += *c.ptr;
    }

    r = make range {10, 0, -1};
    iter (r on int[*] c) {
        std:printfln("range 10:0:-1 %i", *(c.ptr));
        res += *c.ptr + 1;
    }

    r = make range {5, 10};
    iter (r on int[*] c) {
        std:printfln("range 5:10 %i", *(c.ptr));
        res += *c.ptr + 1;
    }

    r = make range {10};
    iter (r on int[*] c) {
        std:printfln("range 10 %i", *(c.ptr));
        res += *c.ptr + 1;
    }

    return res;
}