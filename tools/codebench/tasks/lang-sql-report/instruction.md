o esquema do banco (SQLite) esta em schema.sql. escreve `report.sql` com uma consulta só (um SELECT, pode ter WITH), que nao muda nada no banco e devolve uma linha por cliente, com estas colunas nesta ordem:
- customer_id e name
- orders_2026: quantos pedidos nao cancelados criados em 2026 (inclui o dia 31/12 inteiro)
- ordered_cents: soma de quantity * unit_cents desses pedidos
- paid_cents: soma dos pagamentos desses pedidos
- last_order_id: o pedido mais recente do cliente, de qualquer ano e status; empate na data fica com o maior id; NULL se nao tem pedido
- top_product: o produto com mais unidades nesses pedidos de 2026 nao cancelados; empate fica com o primeiro em ordem alfabetica; NULL se nao tem
- referred: 1 se o cliente trouxe pelo menos um outro cliente, senao 0
clientes sem pedido tambem aparecem, com 0 nas contagens e somas. ordena por ordered_cents do maior pro menor e depois por customer_id. um pedido pode ter varios itens e varios pagamentos, ou nenhum. tem que ser rapido com 20 mil pedidos mesmo sem indice novo.
