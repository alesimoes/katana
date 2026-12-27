cria um cabeçalho C++20, `lru.hpp`, so com a biblioteca padrao, com `template <class K, class V> class LruCache`: um cache que joga fora o item usado ha mais tempo.
- `explicit LruCache(std::size_t capacity)`: capacidade 0 lança std::invalid_argument.
- `V* get(const K& key)`: ponteiro pro valor guardado (e marca como usado agora) ou nullptr.
- `const V* peek(const K& key) const`: igual, mas sem mudar a ordem de uso.
- `void put(K key, V value)`: poe ou troca o valor e marca como usado agora; se passar da capacidade sai o mais antigo.
- `bool erase(const K& key)`, `std::size_t size() const`, `std::size_t capacity() const`.
get, put e erase em tempo constante (com std::hash<K>). tem que funcionar com V que so pode ser movido (std::unique_ptr) e sem construtor padrao. copiar e mover o cache tem que dar certo ou nao compilar: nunca um cache que aponta pra dentro do outro; mover tem que funcionar. compila sem warning com -Wall -Wextra -Wshadow e nao vaza memoria. o cabeçalho pode ser incluido em dois .cpp do mesmo programa.
