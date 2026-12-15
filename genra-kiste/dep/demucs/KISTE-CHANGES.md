# demucs.cpp in GENRA Kiste

The library part (`src/`) of https://github.com/sevagh/demucs.cpp (MIT, Sevag H), commit
4edae497a114de1ccb17ac9b4a2b8fc0144714d7. Changes for KISTE:
- `model.hpp`: `#include <memory>` (std::unique_ptr; other compilers got it by chance).
- `dsp.hpp`: `#include "tensor.hpp"` instead of `<tensor.hpp>`.
