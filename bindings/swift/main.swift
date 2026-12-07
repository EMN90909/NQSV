import Foundation
guard validateNqsv("id name score\n1 alice 95\n2 bob 88\n") else { exit(1) }
print("SWIFT_NQSV_OK")
