module api {
    fn embed:test() int;
}

@embed embed.data on embedded_data

fn embed:test() int {
    iter (embedded_data on ubyte[*] data) {
        std:printf("%bu ", *data.ptr);
    }
    std:printfln("");
    return 0;
}
