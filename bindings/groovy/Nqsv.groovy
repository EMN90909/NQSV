def lines = "id name score\n1 alice 95\n2 bob 88".split("\n")
assert lines.collect { it.trim().split(/ +/).size() }.unique() == [3]
println "GROOVY_NQSV_OK"
