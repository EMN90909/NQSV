fun validateNqsv(s: String): Boolean {
    val lines = s.replace("\r", "").trimEnd('\n').split("\n")
    var cols = -1
    for (l in lines) {
        val f = l.trim().split(Regex(" +"))
        if (f.isEmpty() || f[0].isEmpty()) return false
        if (cols < 0) cols = f.size else if (f.size != cols) return false
    }
    return cols > 0
}
fun main() {
    check(validateNqsv("id name score\n1 alice 95\n2 bob 88\n"))
    println("KOTLIN_NQSV_OK")
}
