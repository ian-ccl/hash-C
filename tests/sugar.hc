module api {
    fn sugar:test() int;
}

fn sugar:test() int {
    if (1 isnt 1)
        return -1;
    if (2 is 1)
        return -1;
    if (not 1)
        return -1;
    if (1 and 0)
        return -1;
    if (0 or 0)
        return -1;
    return 1;
}