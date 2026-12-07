package nqsv
object Nqsv {
  def validate(s: String): Boolean = {
    val cs = s.trim.split("\n").map(_.trim.split(" +").length)
    cs.nonEmpty && cs.distinct.length == 1
  }
  def main(args: Array[String]): Unit = {
    require(validate("id name score\n1 alice 95\n2 bob 88\n"))
    println("SCALA_NQSV_OK")
  }
}
