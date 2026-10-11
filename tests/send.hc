module api {
    fn _send:test() uint;
}

cstruct Person {
    char![] name;
    uint age;
    uint dni;
}

fn Person:move(Person*! a, Person*! b) void {
    b->name = a->name;
    a->name = make char[] {nullptr, 0};
    b->age = a->age;
    a->age = 0;
    b->dni = a->dni;
    a->dni = 0;
}

fn Person:genid(Person!*! p) uint {
    uint res = 0;
    for (int i = 0; i < p->name.size;i++) {
        res += i;
    }
    res+= p->age + p->dni;
    return res;
}

fn _send:test() uint {
    Person p1 = make Person {
        "ian",
        14,
        1234567890
    };
    Person p2 = make Person {
        "", 0,0
    };
    send Person:move &p1, &p2;

    send Person:genid[id] &p2;

    return id;
}