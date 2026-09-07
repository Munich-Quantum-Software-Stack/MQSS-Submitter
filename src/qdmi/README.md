# Vendored QDMI C++ wrapper

These files were absorbed from PyQDMI
(https://github.com/Munich-Quantum-Software-Stack/PyQDMI, branch `qdmi-v12x`)
and are now maintained here. The Python bindings (`src/python/bindings.cpp`)
were not taken; only the C++ loader and handle wrappers are used.

They are **internal to `mqss_submitter`**. Nothing outside this directory may include them. The public interface is `../../include/ISubmitter.h`, which is QDMI-free by design.
