"""Exercise the backend's fail-closed boundary on small, valid LLVM modules."""

from pathlib import Path
import subprocess
import sys
import tempfile

MODULE = '''
target triple = "wasm32-unknown-unknown"
declare i32 @runtime(i32)

define i32 @calls(i32 %x) "wasm-export-name"="calls" {
  %v = call i32 @runtime(i32 %x)
  ret i32 %v
}
define i32 @reads(i32 %x) "wasm-export-name"="reads" {
  %v = load i32, ptr null
  ret i32 %v
}
define i32 @pointer(ptr %p) "wasm-export-name"="pointer" {
  ret i32 0
}
define i32 @internal(i32 %x) {
  ret i32 %x
}
define i32 @good(i32 %x) "wasm-export-name"="good" {
  %v = xor i32 %x, 255
  ret i32 %v
}
'''
CASES = {
    "good": "duplicate export",
    "calls": "unsupported instruction",
    "reads": "unsupported instruction",
    "pointer": "expected an exported",
    "internal": "expected an exported",
    "missing": "expected an exported",
}

with tempfile.TemporaryDirectory() as folder:
    src = Path(folder) / "test.ll"
    obj = Path(folder) / "test.o"
    src.write_text(MODULE)
    command = [sys.argv[1], src, obj, "good"]
    subprocess.run(command, check=True)
    obj.unlink()
    for symbol, reason in CASES.items():
        result = subprocess.run([*command, symbol], capture_output=True, text=True)
        if result.returncode != 1 or reason not in result.stderr or obj.exists():
            sys.exit(f"unexpected result for {symbol}: {result}")
    print(f"PASS: {len(CASES)} invalid export requests rejected without emitting an object")

    # The separate scanline mode is restricted to the renderer signature
    # and must reject runtime dependencies, even behind a valid export.
    row = """
define i32 @bloodtime_row(ptr %o, i32 %n, ptr %a, i32 %na, ptr %t, i32 %nt,
                          ptr %s, i32 %ns, i32 %p, i32 %sec, i32 %date, i32 %now,
                          i32 %start, i32 %status, i32 %ms, i32 %temp)
                          "wasm-export-name"="bloodtime_row" {
  %val = call i32 @runtime(i32 %ms)
  ret i32 %val
}
"""
    for fixture in (MODULE, MODULE + row, MODULE + row.replace(
            'call i32 @runtime(i32 %ms)', 'load i32, ptr @state') + '@state = global i32 0\n'):
        src.write_text(fixture)
        result = subprocess.run([sys.argv[1], src, obj, "--scanline"], capture_output=True, text=True)
        if result.returncode != 1 or 'freestanding BloodTime row' not in result.stderr or obj.exists():
            sys.exit(f"unexpected scanline result: {result}")
    print("PASS: scanline mode rejects missing exports, runtime calls and global loads")
