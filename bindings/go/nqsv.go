package nqsv
import "strings"
func Validate(s string) (int, int, bool) {
    lines := strings.Split(strings.TrimSuffix(s, "\n"), "\n")
    cols := 0
    for i, l := range lines {
        l = strings.TrimSuffix(l, "\r")
        f := strings.Fields(l)
        if len(f) == 0 { return 0, 0, false }
        if i == 0 { cols = len(f) } else if len(f) != cols { return 0, 0, false }
    }
    return len(lines), cols, true
}
