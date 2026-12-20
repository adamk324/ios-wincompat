# VIXL patches

`0001-libcxx-transitive-includes.patch` adds the standard headers that
`src/aarch64/disasm-aarch64.cc` uses but did not include explicitly. libstdc++
happened to provide them transitively; Darwin's libc++ does not.

It is not applied by `scripts/fetch-fex.sh` yet because VIXL is not fetched for
the current CI configuration (the VIXL-based FEX test suite is blocked by an
unrelated disassembler crash on Darwin). Apply it when VIXL is enabled.
