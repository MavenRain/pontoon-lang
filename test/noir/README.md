# test/noir

This directory holds 4 golden Groth16 proofs: elig, elig2, outcome and
share. They are byte copies of the directory test/noir of gavel-lang at
commit 3e6e011.

Each directory holds 7 files: the Noir circuit (Nargo.toml, main.nr), the
prover input (Prover.toml), the R1CS data (r1cs-info.txt) and the snarkjs
files (verification_key.json, proof.json, public.json).

These directories are test vectors of the C reader. They are not pontoon
relations. The command `build/cryptotool noir NAME DIR` reads the snarkjs
files of DIR, does the Groth16 check in C and prints the 14 `def` lines of
the domain data. test/gate.sh runs this command on each directory. The gate
also compares the 14 `def` lines of elig with the elig defs of
test/crypto/g16.lang. The gate does not run nargo or snarkjs.

The directory t2 holds 6 more golden proofs: the pontoon circuits swap,
attest, quote, relref, elig and share (step S8c2b). Each t2 directory holds
the same 7 files. Each t2 circuit has 1 public input, the digest of its
vector in test/crypto/t2.lang. Thus `build/cryptotool noir NAME DIR` prints
10 `def` lines for a t2 directory. The gate compares these lines with the
defs of the same name in test/crypto/t2.lang.

The file r1cs-info.txt holds ANSI color codes (ESC bytes). Do not edit these
files by hand.
