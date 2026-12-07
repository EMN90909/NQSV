const std = @import("std");
const c = @cImport({ @cInclude("nqsv.h"); });
pub fn main() !void {
    const s = "id name score\n1 alice 95\n2 bob 88\n";
    var rows: usize = 0;
    var cols: usize = 0;
    if (c.nqsv_validate(s.ptr, s.len, &rows, &cols) != 0) return error.Fail;
    if (rows != 3 or cols != 3) return error.Fail;
    std.debug.print("ZIG_NQSV_OK\n", .{});
}
