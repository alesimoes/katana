/** Runs async tasks with a concurrency limit, by priority and then by arrival. */
export class TaskQueue {
  #limit;
  #waiting = [];
  #running = 0;
  #idle = [];
  #scheduled = false;

  constructor(concurrency) {
    if (!Number.isInteger(concurrency) || concurrency < 1) throw new RangeError("concurrency must be an integer >= 1");
    this.#limit = concurrency;
  }

  get size() {
    return this.#waiting.length;
  }

  get running() {
    return this.#running;
  }

  add(fn, { priority = 0, signal } = {}) {
    return new Promise((resolve, reject) => {
      if (signal?.aborted) {
        reject(signal.reason);
        return;
      }
      const task = { fn, priority, signal, resolve, reject, onAbort: null };
      if (signal) {
        task.onAbort = () => {
          this.#waiting.splice(this.#waiting.indexOf(task), 1);
          reject(signal.reason);
          this.#checkIdle();
        };
        signal.addEventListener("abort", task.onAbort, { once: true });
      }
      let i = this.#waiting.length;
      while (i > 0 && this.#waiting[i - 1].priority < priority) i--;
      this.#waiting.splice(i, 0, task);
      this.#schedule();
    });
  }

  idle() {
    if (!this.#running && !this.#waiting.length) return Promise.resolve();
    return new Promise((resolve) => this.#idle.push(resolve));
  }

  #schedule() {
    if (this.#scheduled) return;
    this.#scheduled = true;
    queueMicrotask(() => {
      this.#scheduled = false;
      while (this.#running < this.#limit && this.#waiting.length) this.#start(this.#waiting.shift());
    });
  }

  async #start(task) {
    this.#running++;
    task.signal?.removeEventListener("abort", task.onAbort);
    try {
      task.resolve(await task.fn({ signal: task.signal }));
    } catch (e) {
      task.reject(e);
    } finally {
      this.#running--;
      this.#schedule();
      this.#checkIdle();
    }
  }

  #checkIdle() {
    if (this.#running || this.#waiting.length) return;
    for (const resolve of this.#idle.splice(0)) resolve();
  }
}
