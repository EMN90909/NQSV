// SPDX-License-Identifier: Apache-2.0
use std::{io, path::Path, process::Command};
pub fn validate(compiler: &Path, path: &Path) -> io::Result<()> {
    let status = Command::new(compiler).arg("nqsv-check").arg(path).status()?;
    if status.success() { Ok(()) } else { Err(io::Error::new(io::ErrorKind::InvalidData, "NQSV validation failed")) }
}
pub fn convert(compiler: &Path, input: &Path, output: &Path, from: &str, to: &str) -> io::Result<()> {
    if !["csv","tsv","nqsv"].contains(&from) || !["csv","tsv","nqsv"].contains(&to) { return Err(io::Error::new(io::ErrorKind::InvalidInput,"unsupported format")); }
    let status = Command::new(compiler).args(["nqsv-convert",from,to]).arg(input).arg(output).status()?;
    if status.success() { Ok(()) } else { Err(io::Error::new(io::ErrorKind::InvalidData,"conversion failed")) }
}
