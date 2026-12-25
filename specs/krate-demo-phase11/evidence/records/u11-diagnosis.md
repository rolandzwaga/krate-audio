# The red of lane U11 (2026-12-25): the base is off, the code is not

The diagnosis changed nothing: not the base images, not their record, not the tolerance of 0.

## What was done

The code of the phase base (`c91dfcbdb`, the same commit as S11) was checked out on its own, `profundum_tests` was built
there (Release, API off, nothing installed), and `tools/gen-screenshots.js profundum` rendered the 19 images today, with
the profile of `test-profile.mjs`. Every image was then compared as RGBA, tolerance 0.

## What came out

| Compared | Result |
|---|---|
| Phase base rendered today, with HEAD `4c29cc47f` OFF | 19 of 19 equal |
| HEAD OFF with HEAD ON | 19 of 19 equal |
| Phase base rendered today, with S11's base of 03:15 | 1 of 19 equal; the same counts and boxes as U11's red |
| HEAD OFF with `plugins/profundum/images/` | 14 of 19 equal; the other 5 differ at the version label only |

The same code gives other pixels at 03:15 than in the afternoon, so the phase did not change the look. The differences are
1 to 169 pixels per image, at most 45 of 255 per channel. Which state of the machine made S11's render differ is **not
known**.

## What is open

Nothing. The lane's own rule says never to render a new base to make it pass, so the user was asked and ruled the same
day: "Yes, replace the baseline". These images are the base now; S11's own are kept in `F:/tmp/krate-demo-phase11/base-0315/` and its record
in `lane-s11/result-0315.json`. The images are also in `F:/tmp/krate-demo-phase11/phase-base-rendered-today/`:

| Image | SHA-256 |
|---|---|
| `adv-core-spectrum.png` | 6e30c259429a235e0f90141da8f483c1b16cdb8ee766c6ceb6e050ca3055f2ff |
| `adv-excitation-fold.png` | f113d79ddb4c59b185cdd3debac5b57b249e98ae935f7ba7f9f09a6878692f39 |
| `adv-mass.png` | 8878bdf63328cc921f5142ed648acdcbb78163dd1186354495c1a12df6b4cad7 |
| `adv-modulation.png` | e644815cc9fd7dc9b36f675bd2ac96838b1907070c4bd9e10a4679c02dfa57a9 |
| `adv-morph-behaviour.png` | 54d1b2a499d0662c48c25222e2ed018d69249ef8284f997bc33d57b0806404b6 |
| `adv-pitch-envelopes.png` | fb8005b7d87b00af2de465654b3798c9162c21c54cbaae0240fcdce4fdeec852 |
| `adv-settings.png` | f3fa6daec145abf43f1b17249cbd2d4ca4c4736f0bb23c55968cbe5541faf612 |
| `adv-shape-character.png` | 4d12519cfa2226905ab0a2c386907366577283d8d45d5211792936d121aeff7e |
| `adv-stereo-output.png` | 34dbc069b73b43b38fb9bb8b717c60b686cbc194331b9959078305f6da64bee3 |
| `adv-sub-anchor.png` | 6c29d9ae6e64bb4d8106e882af5741322c4a9ce299e365ecf14e234085e9ca79 |
| `card.png` | d3e6b4e81fb288b6c5d2449490a20967308fc91b6a7e43f08455cdb1798dac9b |
| `editor-advanced.png` | 03c91562502266e5fb6db9e7ba3b1e3c46f34fac34a36331903dd8d80c220ca0 |
| `editor-main.png` | 9bf7ba7b82471dc655edbaf287a6168a5f6158a6c73b6a2899cb704a4e2d7f66 |
| `header.png` | fbf6e216494d67c22c316bb432c187d1ff30874b86b159279d58a607d7aed0f9 |
| `hero.png` | 9bf7ba7b82471dc655edbaf287a6168a5f6158a6c73b6a2899cb704a4e2d7f66 |
| `main-anchor.png` | 4ac70c7bee8bdd16c0da9a110d505212b216336ea198691e2578b619e05959f9 |
| `main-bass-morph.png` | ca462ff6ff4b4ba30945a033faeddf4c61ff7dc9ab1976f2303530c446b1f7f9 |
| `main-mass.png` | 894844608d416ae90553c0397ccb8e34e55c9a68798d222bf90da60cca681d8c |
| `og-image.png` | 7aba6dd9bf930fa335d92910ca7a9c7124eb5233763d665aa9d00d8f6b9e6646 |
