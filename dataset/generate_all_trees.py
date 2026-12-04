"""Generate every unrooted tree on 1–15 vertices with up to 100 distinct labelings."""

import argparse
import json
import random
from collections import deque
from pathlib import Path
from statistics import pvariance
from tempfile import TemporaryDirectory

if __package__:
    from .generate import SEED, describe_tree
else:
    from generate import SEED, describe_tree


SAMPLES_DIR = Path(__file__).resolve().parents[1] / "samples"


def class_key(adj):
    """Canonical encoding of the rooted branches at the one or two tree centers."""
    degree = list(map(len, adj))
    centers = [v for v, d in enumerate(degree) if d <= 1]
    remaining = len(adj)
    while remaining > 2:
        remaining -= len(centers)
        next_layer = []
        for v in centers:
            for u in adj[v]:
                degree[u] -= 1
                if degree[u] == 1:
                    next_layer.append(u)
        centers = next_layer

    def branch(v, parent):
        children = sorted(branch(u, v) for u in adj[v] if u != parent)
        return "(" + "".join(children) + ")"

    if len(centers) == 1:
        return branch(centers[0], None)
    a, b = centers
    return "|".join(sorted((branch(a, b), branch(b, a))))


def tree_classes(max_n):
    # Every nontrivial tree has a leaf. Removing it gives a class in the
    # previous layer, so attaching a leaf at every vertex covers the next layer.
    layer = {"()": ((),)}
    for n in range(1, max_n + 1):
        yield n, layer
        if n == max_n:
            break
        next_layer = {}
        for adj in layer.values():
            for v in range(n):
                grown = adj[:v] + (adj[v] + (n,),) + adj[v + 1:] + ((v,),)
                next_layer.setdefault(class_key(grown), grown)
        layer = next_layer


def relabel(edges, labels):
    pairs = ((labels[u], labels[v]) for u, v in edges)
    return tuple(sorted((u, v) if u < v else (v, u) for u, v in pairs))


def distinct_labelings(adj, limit, rng):
    edges = tuple((u, v) for u, neighbors in enumerate(adj) for v in neighbors if u < v)
    labels = list(range(len(adj)))
    seen = {}
    for _ in range(2 * limit):
        rng.shuffle(labels)
        seen[relabel(edges, labels)] = None
        if len(seen) == limit:
            return seen.keys()

    # Adjacent swaps generate every permutation. Exhausting this queue proves
    # that every labeling was found, even for highly symmetric trees.
    queue = deque(seen)
    swaps = []
    for i in range(len(adj) - 1):
        swap = list(range(len(adj)))
        swap[i], swap[i + 1] = swap[i + 1], swap[i]
        swaps.append(swap)
    while queue:
        current = queue.popleft()
        for swap in swaps:
            candidate = relabel(current, swap)
            if candidate not in seen:
                seen[candidate] = None
                if len(seen) == limit:
                    return seen.keys()
                queue.append(candidate)
    return seen.keys()


def generate_dataset(output, max_n, limit, seed):
    rng = random.Random(seed)
    output.parent.mkdir(parents=True, exist_ok=True)
    total = 0
    class_sizes = []
    with TemporaryDirectory(dir=output.parent, prefix=output.name + ".") as scratch:
        temporary = Path(scratch) / output.name
        with temporary.open("w", encoding="utf-8") as out:
            out.write("[\n")
            for n, layer in tree_classes(max_n):
                rows = 0
                nodes = list(range(n))
                for class_number, key in enumerate(sorted(layer), 1):
                    examples = distinct_labelings(layer[key], limit, rng)
                    class_sizes.append(len(examples))
                    for example, edges in enumerate(examples, 1):
                        entry = {
                            "name": f"tree_{n:02d}_{class_number:04d}_{example:03d}",
                            "tree_class": key,
                            "description": f"Tree on {n} vertices",
                            "gen_algo": "class_relabeling",
                            "params": {"n": n},
                            "properties": describe_tree(n, edges),
                            "nodes": nodes,
                            "edges": edges,
                        }
                        if total or rows:
                            out.write(",\n")
                        out.write(json.dumps(entry, separators=(",", ":")))
                        rows += 1
                total += rows
                print(f"n={n}: {len(layer)} classes, {rows} examples", flush=True)
            out.write("\n]\n")
        temporary.replace(output)
    print(f"{total} examples written to {output} ({output.stat().st_size:,} bytes)")
    print(f"Population variance of examples per tree class: {pvariance(class_sizes):.6f}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--max-n", "--maxn", type=int, choices=range(1, 16), default=15,
                        help="maximum number of vertices (default: 15)"
    )
    parser.add_argument("--limit", type=int, choices=range(1, 101), metavar="1..100", default=100,
                        help="maximum distinct examples per tree class (default: 100)"
    )
    parser.add_argument("--seed", type=int, default=SEED)
    parser.add_argument("--output", type=Path,
                        help="output path (default: samples/all_trees_leq<max-n>_limit<limit>.json)"
    )
    args = parser.parse_args()
    output = args.output or SAMPLES_DIR / f"all_trees_leq{args.max_n}_limit{args.limit}.json"
    generate_dataset(output, args.max_n, args.limit, args.seed)
