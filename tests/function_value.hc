module api {
    fn function_value:apply(fn_value(int, int) bool predicate, int left, int right) bool;
}

fn function_value:apply(fn_value(int, int) bool predicate, int left, int right) bool {
    return predicate(left, right);
}

fn function_value:invoke_zero(fn_value() uint callback) uint {
    return callback();
}
