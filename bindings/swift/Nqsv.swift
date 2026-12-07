import Foundation
public func validateNqsv(_ s: String) -> Bool {
    let lines = s.split(separator: "\n")
    var cols = -1
    for l in lines {
        let f = l.split(separator: " ")
        if f.isEmpty { return false }
        if cols < 0 { cols = f.count } else if f.count != cols { return false }
    }
    return cols > 0
}
