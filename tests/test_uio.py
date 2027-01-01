"""Checks both solvers against each other, an independent UIO checker, and the published results.

    python -m pytest
"""
import csv
import importlib.util
import itertools
import os
import random
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[1]
DATASETS = {  # dataset -> (brute-force results, successor tree results, machines to rerun)
    "high_diversity_fsms.txt": ("bruteforce_analytics.csv", "successorTree_analytics.csv", 400),
    "low_diversity_fsms.txt": ("low_diversity_bf_analytics.csv", "low_diversity_st_analytics.csv", 250),
    "convergent_fsms.txt": ("convergent_bf_analytics.csv", "convergent_st_analytics.csv", 60),
}


@pytest.fixture(scope="session")
def solvers(tmp_path_factory):
    """Both programs, built with the flags from the README. Returns run(solver, text) -> rows."""
    folder = tmp_path_factory.mktemp("build")
    compiler = os.environ.get("CXX") or shutil.which("g++")
    if not compiler:
        pytest.skip("no C++ compiler")
    # Its own folder first: in Git Bash, MinGW otherwise picks up Git's DLLs and fails silently.
    env = {**os.environ, "PATH": os.path.dirname(compiler) + os.pathsep + os.environ["PATH"]}
    for name in ("bruteForce", "successorTree"):
        subprocess.run([compiler, "-O3", "-DNDEBUG", "-std=c++17", "-Wall", "-Wextra", "-Werror", "-static",
                        str(ROOT / "source" / f"{name}.cpp"), "-o", str(folder / f"{name}.exe")], check=True, env=env)

    def run(name, text):
        (folder / "in.txt").write_text(text, newline="\n")
        subprocess.run([str(folder / f"{name}.exe"), str(folder / "in.txt"), str(folder / "out.csv")], check=True)
        with open(folder / "out.csv", newline="") as f:
            return [{k: v for k, v in row.items() if k != "TimeMs"} for row in csv.DictReader(f)]

    return run


def read_machines(path, count):
    """The first `count` machines of a dataset: their text, and [(states, {(state, input): (next, output)})]."""
    lines, machines = [], []
    with open(path) as f:
        for line in f:
            if not line.strip():
                continue
            if len(machines) == count:
                break
            _, states, transitions, *_ = map(int, line.split())
            lines.append(line)
            table = {}
            for row in itertools.islice(f, transitions):
                lines.append(row)
                src, dst, symbol, output = row.split()
                table[int(src), symbol] = (int(dst), output)
            machines.append((states, table))
    return "".join(lines), machines


def outputs(table, state, sequence):
    """What the machine prints for a sequence, up to where it has no transition."""
    printed = []
    for symbol in sequence:
        if (state, symbol) not in table:
            return (*printed, None)
        state, output = table[state, symbol]
        printed.append(output)
    return tuple(printed)


def is_uio(states, table, target, sequence):
    wanted = outputs(table, target, sequence)
    return None not in wanted and all(
        outputs(table, s, sequence) != wanted for s in range(1, states + 1) if s != target)


@pytest.mark.parametrize("dataset", DATASETS)
def test_solvers_reproduce_the_published_results(solvers, dataset):
    """Every column but the timings has to match, and every sequence has to be a real UIO."""
    brute_csv, tree_csv, count = DATASETS[dataset]
    text, machines = read_machines(ROOT / "data" / dataset, count)
    found = {}
    for solver, published in (("bruteForce", brute_csv), ("successorTree", tree_csv)):
        found[solver] = solvers(solver, text)
        with open(ROOT / "results" / published, newline="") as f:
            expected = itertools.islice(csv.DictReader(f), len(found[solver]))
            assert found[solver] == [{k: v for k, v in row.items() if k != "TimeMs"} for row in expected]

    targets = [(states, table, s) for states, table in machines for s in range(1, states + 1)]
    assert len(targets) == len(found["bruteForce"]) == len(found["successorTree"])
    for (states, table, target), row in zip(targets, found["successorTree"]):
        if row["Outcome"] == "Found":
            assert is_uio(states, table, target, row["UIO_Sequence"].split())


def test_solvers_match_exhaustive_search_on_small_machines(solvers):
    """Random machines, some with missing transitions: shortest length and existence, up to length 5."""
    rng = random.Random(7)
    machines, text = [], ""
    for i in range(150):
        states = rng.randint(2, 6)
        table = {(s, x): (rng.randint(1, states), str(rng.randint(0, 1)))
                 for s in range(1, states + 1) for x in "ab" if rng.random() > 0.1}
        if {x for _, x in table} != {"a", "b"}:
            continue
        machines.append((states, table))
        text += f"{i} {states} {len(table)} 2 2 0\n"
        text += "".join(f"{s} {d} {x} {o}\n" for (s, x), (d, o) in table.items())
    brute, tree = solvers("bruteForce", text), solvers("successorTree", text)

    rows = iter(zip(brute, tree))
    for states, table in machines:
        for target in range(1, states + 1):
            b, t = next(rows)
            assert b["Outcome"] == t["Outcome"]
            shortest = next((n for n in range(1, 6) for seq in itertools.product("ab", repeat=n)
                             if is_uio(states, table, target, seq)), None)
            if shortest:
                assert b["SeqLength"] == t["SeqLength"] == str(shortest)
            elif b["Outcome"] == "Found":
                assert int(b["SeqLength"]) > 5


def test_generator_reproduces_the_shipped_datasets(tmp_path, monkeypatch):
    path = ROOT / "source" / "helper_algorithms" / "fsm_generator.py"
    spec = importlib.util.spec_from_file_location("fsm_generator", path)
    generator = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(generator)
    monkeypatch.setattr(generator, "DATA_DIR", str(tmp_path))
    generator.main()
    for name in ("low_diversity_fsms.txt", "convergent_fsms.txt"):
        assert (tmp_path / name).read_bytes() == (ROOT / "data" / name).read_bytes()


def test_no_state_in_the_convergent_dataset_has_a_uio():
    """Every state has a partner that reacts identically to everything."""
    _, machines = read_machines(ROOT / "data" / "convergent_fsms.txt", 700)
    assert len(machines) == 700
    for states, table in machines:
        for s in range(1, states, 2):
            assert all(table[s, x] == table[s + 1, x] for x in "abc")
