from collections import OrderedDict

class LRUCache:
    def __init__(self, capacity):
        self.capacity = capacity
        self.data = OrderedDict()

    def get(self, key):
        raise NotImplementedError

    def put(self, key, value):
        raise NotImplementedError
