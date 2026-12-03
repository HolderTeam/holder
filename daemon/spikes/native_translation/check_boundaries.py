"""Compare ICU sentence boundaries with hand-labeled prose examples."""

import argparse
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory


CASES = {
    "de": [
        ("Die Sitzung beginnt am 7. September.", "Danach ist der Saal frei."),
        ("Frau Dr. Weber leitet die Sitzung.", "Sie nimmt Fragen entgegen."),
        ("Wir öffnen am Montag, den 7. September, wieder.", "Frau Dr. Weber hilft."),
        ("Das Paket wiegt 2,5 kg.", "Versendet wird es morgen."),
    ],
    "fr": [
        ("M. Dupont ouvre la séance.", "Mme Martin présente le rapport."),
        ("La réunion commence à 9 h 30.", "Elle se termine à midi."),
        ("Elle a payé 12,50 €.", "Le reçu est dans le dossier."),
    ],
    "es": [
        ("La Dra. Pérez abre la sesión.", "El público puede hacer preguntas."),
        ("La sala abre a las 9.30 h.", "El taller comienza a las diez."),
        ("La entrada cuesta 12,50 euros.", "El recibo está en la carpeta."),
    ],
    "fi": [
        ("Kokous alkaa 7. syyskuuta.", "Sen jälkeen sali on vapaa."),
        ("Niitä käytetään esim. kirjastossa.", "Ohje löytyy verkosta."),
        ("Yksi matka maksaa 2,50 euroa.", "Lippu on voimassa tunnin."),
    ],
    "sv": [
        ("Biblioteket öppnar kl. 9.30.", "Barn får låna böcker gratis."),
        ("Dr. Lind besvarar frågorna.", "Broschyren finns i receptionen."),
        ("Det kostar 12,50 kr.", "Du kan be om ett kvitto."),
    ],
}


def boundary_offsets(sentences):
    offset = 0
    positions = []
    for sentence in sentences:
        offset += sum(not character.isspace() for character in sentence)
        positions.append(offset)
    return set(positions[:-1])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("probe", type=Path)
    probe = parser.parse_args().probe.resolve()
    with TemporaryDirectory() as temp:
        fixture = Path(temp) / "sentences.txt"
        for language, examples in CASES.items():
            for locale in (language, f"{language}@ss=standard"):
                extra = missed = 0
                for expected in examples:
                    original = " ".join(expected)
                    fixture.write_text(original, encoding="utf-8")
                    actual = subprocess.check_output(
                        [probe, "--boundaries", locale, fixture], encoding="utf-8"
                    ).splitlines()
                    if "".join(original.split()) != "".join("".join(actual).split()):
                        raise RuntimeError("The iterator dropped or changed input text")
                    observed = boundary_offsets(actual)
                    reference = boundary_offsets(expected)
                    extra += len(observed - reference)
                    missed += len(reference - observed)
                    if observed != reference:
                        print(f"  {locale}  expected {' | '.join(expected)}")
                        print(f"  {locale}    actual {' | '.join(actual)}")
                print(f"{locale}: {len(examples)} examples, {extra} extra, {missed} missed")


if __name__ == "__main__":
    main()
