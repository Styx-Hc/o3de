# flatbuffers (vendored)

The headers in `include/flatbuffers` are copied from the **Effekseer 1.80.7 release tree**, which vendors
its own flatbuffers copy at `Dev/Cpp/3rdParty/flatbuffers`:

`https://github.com/effekseer/Effekseer/tree/1807/Dev/Cpp/3rdParty/flatbuffers/include/flatbuffers`

This is deliberate: Effekseer's generated network headers (`Network/data/*_generated.h`) were produced by
this exact flatbuffers generation, and a newer upstream flatbuffers rejects them (`VerifyField` changed
signature). Copying the release's own copy removes the version-matching problem.

Files copied: `flatbuffers.h`, `base.h`, `stl_emulation.h`, `util.h`, `hash.h`. `LICENSE` is the upstream
Apache-2.0 text. Only the network layer compiles against them; no gem header exposes flatbuffers types and
no flatc step is needed (the generated headers are part of the vendored Effekseer sources).

Do not upgrade these headers independently of Effekseer; upgrading Effekseer means re-copying its
flatbuffers directory in the same change.
