from collections import deque

class RingBuffer:
    """Keeps the last `capacity` items; deque(maxlen=n) does exactly this."""

    def __init__(self, capacity):
        self.data = deque(maxlen=capacity)

    def push(self, x):
        self.data.append(x)          # the oldest is dropped when full

    def pop(self):
        return self.data.popleft() if self.data else None

    def __len__(self):
        return len(self.data)

# --- tests ---
import random
r, ref = RingBuffer(5), []
for t in range(2000):
    if random.randrange(3):
        r.push(t)
        ref = (ref + [t])[-5:]
    else:
        assert r.pop() == (ref.pop(0) if ref else None)
    assert len(r) == len(ref)
print("ok")
