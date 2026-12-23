/** Numbers to take out cheapest first */
export class Queue {
  private readonly heap: [cost: number, value: number][] = [];

  add (cost: number, value: number): void {
    const { heap } = this;
    let at = heap.length;
    while (at > 0) {
      const parent = (at - 1) >> 1;
      if (heap[parent][0] <= cost) {
        break;
      }
      heap[at] = heap[parent];
      at = parent;
    }
    heap[at] = [cost, value];
  }

  take (): [cost: number, value: number] | undefined {
    const { heap } = this;
    const first = heap[0] as [number, number] | undefined;
    const last = heap.pop();
    if (heap.length > 0 && last !== undefined) {
      let at = 0;
      for (let child = 1; child < heap.length; child = at * 2 + 1) {
        if (child + 1 < heap.length && heap[child + 1][0] < heap[child][0]) {
          child++;
        }
        if (heap[child][0] >= last[0]) {
          break;
        }
        heap[at] = heap[child];
        at = child;
      }
      heap[at] = last;
    }
    return first;
  }
}
