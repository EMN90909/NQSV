pub fn validate(input: &str) -> Result<(usize, usize), i32> {
    let mut header_cols = 0usize;
    let mut rows = 0usize;
    for (idx, line) in input.lines().enumerate() {
        let line = line.strip_suffix('\r').unwrap_or(line);
        if line.is_empty() { return Err(-2); }
        let cols = line.split(' ').filter(|s| !s.is_empty()).count();
        if cols == 0 { return Err(-2); }
        if idx == 0 { header_cols = cols; } else if cols != header_cols { return Err(-3); }
        rows += 1;
    }
    Ok((rows, header_cols))
}
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn test_nqsv() {
        let (r, c) = validate("id name score\n1 alice 95\n2 bob 88\n").unwrap();
        assert_eq!((r, c), (3, 3));
    }
}
