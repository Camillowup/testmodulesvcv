# Third-party code in GENRA Kiste

| What | Where | Licence | Source |
| --- | --- | --- | --- |
| dr_mp3, dr_flac, dr_wav (David Reid) | `dep/dr_*.h` | Public Domain (Unlicense) or MIT-0 | https://github.com/mackron/dr_libs |
| Signalsmith Stretch (Signalsmith Audio) | `dep/signalsmith-stretch` | MIT | https://github.com/Signalsmith-Audio/signalsmith-stretch |
| Signalsmith Linear (Signalsmith Audio) | `dep/signalsmith-linear` | MIT | https://github.com/Signalsmith-Audio/linear |
| demucs.cpp (Sevag H) – the stems | `dep/demucs` (changes: `dep/demucs/KISTE-CHANGES.md`) | MIT | https://github.com/sevagh/demucs.cpp |
| Eigen (header-only, used by demucs.cpp; at build time, not in this repo) | – | MPL-2.0 | https://eigen.tuxfamily.org |

**The stem model is not part of the plugin.** On request (right-click › Stems › Download), KISTE downloads the Demucs v4
fine-tuned weights (htdemucs_ft, Meta AI: Rouard, Massa, Défossez) as converted for demucs.cpp from
https://huggingface.co/datasets/Retrobear/demucs.cpp (tagged MIT there). Meta has described these weights as provided
for research (they were trained with MUSDB18); check their terms for your use.

All are compatible with GPL-3.0. Everything else in this plugin: GPL-3.0-only, Bastian Ofner.
