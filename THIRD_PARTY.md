# 別人的東西和各自的條款

沒有列在這裡的，都以 [Apache License 2.0](LICENSE) 授權，包括 `films/ruins`、`films/restaurant`、`examples/cinema`、`examples/runner` 的參考圖（作者自己生成的）。

| 東西 | 在哪裡 | 條款 |
|---|---|---|
| 人物底模，改自 Google 的 [GNM](https://github.com/google/GNM) | `assets/human/base.bin`、`assets/human/faces.bin`（頂點接法） | Apache License 2.0，著作權屬於 Google LLC。改了什麼：[`assets/human/NOTICE.md`](assets/human/NOTICE.md)；全文：[`assets/human/LICENSE-Apache-2.0.txt`](assets/human/LICENSE-Apache-2.0.txt) |
| AgX 色調曲線的近似式和矩陣，來自 [Minimal AgX Implementation](https://iolite-engine.com/blog_posts/minimal_agx_implementation)；AgX 是 Troy Sobotka 設計的 | `engine/gfx/shaders/post.comp`、`web/live/glsl/post.frag.glsl`（也編在 `web/live/engine.wasm.gz` 裡） | MIT，全文在下面 |
| [SQLite](https://www.sqlite.org/) | `third_party/sqlite/` | 公有領域 |
| 動作片段，用 kimodo.cpp 和 NVIDIA 的 Kimodo SOMA RP v1.1 模型產生 | `assets/motion/` | 模型的條款是 [NVIDIA Open Model License](https://www.nvidia.com/en-us/agreements/enterprise-software/nvidia-open-model-license/)；模型不在這裡 |
| Gustave Caillebotte《巴黎街道，雨天》，1877 | `examples/street/reference.jpg` | 公有領域 |

## AgX 近似式（MIT License）

Copyright (c) 2024 Missing Deadlines (Benjamin Wrensch)

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
