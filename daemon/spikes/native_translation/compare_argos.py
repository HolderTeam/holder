"""Measure uncached Argos translations with the same model and CPU settings."""

import argparse
import os
from pathlib import Path
from statistics import median
import sys
from time import perf_counter


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("package", type=Path)
    parser.add_argument("input", type=Path)
    args = parser.parse_args()

    started = perf_counter()
    os.environ.update(
        ARGOS_DEVICE_TYPE="cpu",
        ARGOS_COMPUTE_TYPE="float32",
        ARGOS_INTER_THREADS="1",
        ARGOS_INTRA_THREADS="1",
        ARGOS_BEAM_SIZE="4",
        ARGOS_BATCH_SIZE="32",
        ARGOS_CHUNK_TYPE="ARGOSTRANSLATE",
    )
    from argostranslate.package import Package
    from argostranslate.translate import Language, PackageTranslation

    text = args.input.read_text(encoding="utf-8").strip()
    package = Package(args.package)
    engine = PackageTranslation(
        Language(package.from_code, package.from_name),
        Language(package.to_code, package.to_name),
        package,
    )
    ready = perf_counter()
    output = engine.translate(text)
    first = perf_counter()
    samples = []
    for _ in range(5):
        start = perf_counter()
        repeated = engine.translate(text)
        samples.append(perf_counter() - start)
        if repeated != output:
            raise RuntimeError("Repeated translation changed")
    print(output)
    print(
        f"setup_ms={(ready - started) * 1000:.2f} "
        f"first_result_ms={(first - started) * 1000:.2f} "
        f"warm_median_ms={median(samples) * 1000:.2f}",
        file=sys.stderr,
    )


if __name__ == "__main__":
    main()
