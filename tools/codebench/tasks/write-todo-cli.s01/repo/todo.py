import json, os, sys

USO = "uso: todo.py add TEXTO... | list | done N | rm N"


def carregar(path):
    raise NotImplementedError


def salvar(path, itens):
    raise NotImplementedError


def indice(arg, itens):
    raise NotImplementedError


def main(argv):
    raise NotImplementedError


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8")
    sys.exit(main(sys.argv[1:]))
