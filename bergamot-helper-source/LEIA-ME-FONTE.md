# Código-fonte do helper de tradução (dat_translator.exe)

O `dat_translator.exe` usa o motor Bergamot (Mozilla Public License 2.0). Este arquivo oferece o código-fonte correspondente, conforme a MPL 2.0.

## Versões de origem
- Bergamot translator: v0.4.4, commit `5ae1b1ebb3fa9a3eabed8a64ca6798154bd486eb`
  https://github.com/mozilla/bergamot-translator
- ssplit-cpp: commit `49fde6df7ee9199aedb9571be800448192e3515c`
  https://github.com/ugermann/ssplit-cpp
- marian-dev: commit `199201eb89b2941afdadb14164e936d412f897ad`
  https://github.com/marian-nmt/marian-dev
- sentencepiece (dentro do marian-dev): commit `3ffdc0065a03cadd9d0e5e123aaf9b6ea7ffb05d`

## Arquivos alterados em relação às versões acima
- `bergamot-v0.4.4-app-cmake.patch`: 2 linhas em `app/CMakeLists.txt` (inclui o alvo do helper).
- `dat_translator.cpp`: programa novo do helper (arquivo adicionado em `app/`).
- `ssplit-cpp.patch`: `add_definitions(-DPCRE2_STATIC)` em `CMakeLists.txt`.
- `intgemm-os-avx.patch`: intgemm/intgemm.cc. Escolhe AVX2/AVX-512 só se o sistema operacional liberou os registradores (OSXSAVE e XCR0); antes escolhia só pelo CPUID, e um PC com AVX-512 não liberado derrubava o helper.
- `sentencepiece.patch`: ajuste do `hash.h` do protobuf-lite (fallback para `std::map` no MSVC 2015 ou posterior).

## Como reproduzir
1. Clonar os repositórios nos commits acima (com submódulos).
2. Aplicar os patches: `git apply <arquivo>.patch` em cada repositório.
3. Copiar `dat_translator.cpp` para `app/` do Bergamot.
4. Compilar pelo CMake (MSVC, OpenBLAS x64, sem MKL).

Licenças: `Bergamot-LICENSE.txt`, `ssplit-cpp-LICENSE.md`, `marian-dev-LICENSE.md`.
