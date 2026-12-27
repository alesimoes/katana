faz um modulo JavaScript `taskqueue.mjs` (Node 20, sem dependencias) que exporta a classe `TaskQueue`, uma fila de tarefas assincronas com limite de execuçoes ao mesmo tempo:
- `new TaskQueue(concurrency)`: RangeError se nao for um inteiro >= 1.
- `add(fn, { priority = 0, signal } = {})`: guarda a tarefa e devolve uma promise com o resultado (ou o erro) de `fn({ signal })`. fn pode ser sincrona, e pode lançar erro sincrono. a execuçao começa em ordem de prioridade, maior primeiro; com a mesma prioridade, por ordem de chegada. add nunca lança erro, e fn nunca roda dentro da chamada de add (so depois).
- `signal` (AbortSignal): se abortar antes de a tarefa começar (ou ja estiver abortado), ela sai da fila sem rodar e a promise é rejeitada com `signal.reason`; depois de começar quem trata é a propria fn. nao pode deixar listener sobrando no signal quando a tarefa começa ou termina.
- `idle()`: promise que resolve quando nao tem nada esperando nem rodando (na hora, se ja estiver parada). erro de tarefa nao rejeita o idle.
- `size` (esperando) e `running` (rodando), so leitura.
um erro numa tarefa nao para as outras, e a fila nao pode gerar unhandledRejection alem das promises que ela devolveu.
