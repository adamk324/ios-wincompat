# Third-Party Notices

This repository currently contains only original code and documentation. No
upstream component is vendored or linked yet.

When upstream components are integrated, their license texts will be included
with the distributed binaries and source.

| Component | Project | License | Pinned audit commit |
| --- | --- | --- | --- |
| FEX-Emu | https://github.com/FEX-Emu/FEX | MIT | `9e48af430ede0a47ed31fad0d76e1aebe8e1549e` |
| Wine | https://github.com/wine-mirror/wine | LGPL-2.1-or-later | `c8cb72863a2413b76c292ed9f2bd79cfcd1ecb32` |
| DXMT | https://github.com/3Shain/dxmt | LGPL-2.1-or-later | `f9bff574266e135291e00099de2268738b1f72ce` |
| MoltenVK | https://github.com/KhronosGroup/MoltenVK | Apache-2.0 | `5189f8de86ec365860f63bf1da736815cfaea5cd` |

Additional transitive dependencies (for example FEX build dependencies such as
fmt, xxhash, and vixl, or MoltenVK's SPIRV-Cross) will be listed with their own
licenses when fetched.
