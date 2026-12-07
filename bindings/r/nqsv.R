lines <- strsplit("id name score\n1 alice 95\n2 bob 88", "\n")[[1]]
counts <- sapply(lines, function(l) length(strsplit(trimws(l), " +")[[1]]))
stopifnot(length(unique(counts)) == 1 && counts[1] == 3)
cat("R_NQSV_OK\n")
