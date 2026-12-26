#!/usr/bin/env python3
# The page with the WebAssembly inside: page.py web/index.html genra-fm.wasm out.html
import base64, gzip, sys
page = open(sys.argv[1], encoding="utf-8").read()
wasm = gzip.compress(open(sys.argv[2], "rb").read(), 9)
assert "/*WASM*/" in page
open(sys.argv[3], "w", encoding="utf-8").write(page.replace("/*WASM*/", base64.b64encode(wasm).decode()))
