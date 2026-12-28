type Handler<P> = (payload: P) => void;
type Args<P> = [P] extends [undefined] ? [] : [payload: P];

interface Entry<P> {
  readonly handler: Handler<P>;
  readonly once: boolean;
}

/** Event emitter whose names and payloads come from the `Events` map. */
export class Emitter<Events extends Record<string, unknown>> {
  readonly #entries: { [K in keyof Events]?: readonly Entry<Events[K]>[] } = {};

  on<K extends keyof Events>(name: K, handler: Handler<Events[K]>): () => void {
    return this.#add(name, { handler, once: false });
  }

  once<K extends keyof Events>(name: K, handler: Handler<Events[K]>): () => void {
    return this.#add(name, { handler, once: true });
  }

  off<K extends keyof Events>(name: K, handler: Handler<Events[K]>): boolean {
    const entry = this.#list(name).find((e) => e.handler === handler);
    if (!entry) return false;
    this.#remove(name, entry);
    return true;
  }

  emit<K extends keyof Events>(name: K, ...args: Args<Events[K]>): number {
    const payload = args[0] as Events[K];
    const entries = this.#list(name);
    const errors: unknown[] = [];
    for (const entry of entries) {
      if (entry.once) this.#remove(name, entry);
      try {
        entry.handler(payload);
      } catch (e: unknown) {
        errors.push(e);
      }
    }
    if (errors.length > 0) throw new AggregateError(errors, `${errors.length} handler(s) of ${String(name)} failed`);
    return entries.length;
  }

  next<K extends keyof Events>(name: K): Promise<Events[K]> {
    return new Promise<Events[K]>((resolve) => {
      this.once(name, resolve);
    });
  }

  // lists are never changed in place, so a running emit keeps the one it started with
  #list<K extends keyof Events>(name: K): readonly Entry<Events[K]>[] {
    return this.#entries[name] ?? [];
  }

  #add<K extends keyof Events>(name: K, entry: Entry<Events[K]>): () => void {
    this.#entries[name] = [...this.#list(name), entry];
    return () => this.#remove(name, entry);
  }

  #remove<K extends keyof Events>(name: K, entry: Entry<Events[K]>): void {
    this.#entries[name] = this.#list(name).filter((e) => e !== entry);
  }
}
