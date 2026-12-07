package nqsv
import "testing"
func TestValidate(t *testing.T) {
    r, c, ok := Validate("id name score\n1 alice 95\n2 bob 88\n")
    if !ok || r != 3 || c != 3 { t.Fatalf("failed: %d %d %v", r, c, ok) }
}
