"""Generate deterministic synthetic inputs for the memory simulator."""
from pathlib import Path
import random
root = Path(__file__).resolve().parent
rng = random.Random(42)
(root / 'BACKING_STORE.bin').write_bytes(bytes((i * 37 + 11) % 256 for i in range(65536)))
(root / 'addresses.txt').write_text(''.join(f'{rng.randrange(65536)}\n' for _ in range(1000)))
