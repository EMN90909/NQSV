public class Nqsv {
    public static int validate(String s) {
        String[] lines = s.replace("\r", "").split("\n");
        int cols = -1;
        for (String l : lines) {
            if (l.isEmpty()) continue;
            String[] f = l.trim().split(" +");
            if (cols < 0) cols = f.length;
            else if (f.length != cols) return -1;
        }
        return cols > 0 ? 0 : -1;
    }
    public static void main(String[] args) {
        if (validate("id name score\n1 alice 95\n2 bob 88\n") != 0) System.exit(1);
        System.out.println("JAVA_NQSV_OK");
    }
}
