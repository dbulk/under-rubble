/** Shows what an order would clear or build before it's given, and says why one can't be. For development only, like
 * the rest of core.html. */
import { LONGEST_SIDE, ORDERS, THINGS, type Order, type Preview, type Refusal } from './core.ts';
import { JOB_COLORS, type View } from './plan.ts';

type Aimed = Omit<Order, 'tick'>;

export const REFUSED = '#ff5a48';

/** In words, for whoever gave it */
export function whyNot (why: Refusal, { person, kind, material }: Aimed): string {
  switch (why) {
    case 'late': return 'that tick has been.';
    case 'unknown': return 'there is no such order.';
    case 'person': return `there is no miner ${person}.`;
    case 'material': return `${material ?? 'nothing'} is no use for that.`;
    case 'small': return kind === 'house' ? 'it needs to be at least 3 wide and 5 tall, for two floors and the hatch between them.' : kind === 'home' ? 'it needs to be at least 2 wide and 2 tall, for the bed and the door.' : kind === 'build' ? 'it needs to be at least 2 tall, for the door.' : 'it has no size.';
    case 'large': return `it can be at most ${LONGEST_SIDE} wide and ${LONGEST_SIDE} tall.`;
    case 'far': return 'that is outside the world.';
    case 'solid': return 'it is solid there.';
    case 'chest': return kind === 'dig' ? 'the main chest stands on it.' : 'it would cover the main chest.';
    case 'role': return 'there is no such role.';
  }
}

/** The inside, and for a room the walls around it and its door, and what's between two floors. All in red if it can't be done. `told` is what the
 * simulation last said of it, which may have been for a tile or two away. */
export function drawPreview (context: CanvasRenderingContext2D, { across, down, scale }: View, { kind, x, y, size }: Aimed, told: Preview & { readonly order: Aimed } | undefined): void {
  if (size === undefined) return;
  const { wide } = size;
  const tall = kind === 'field' ? 1 : size.tall; // it's only the row along the bottom
  const box = (left: number, top: number, width: number, height: number) =>
    [across(left), down(top), across(left + width) - across(left), down(top + height) - down(top)] as const;
  const inside = box(x, y + size.tall - tall, wide, tall);
  const hasWalls = (ORDERS[kind] as readonly string[]).includes('material');
  context.save();
  context.fillStyle = context.strokeStyle = told?.refused ? REFUSED : JOB_COLORS[kind === 'house' ? 'hall' : kind as 'clear' | 'build' | 'home' | 'field'];
  context.lineWidth = Math.max(1, scale / 10);
  context.globalAlpha = 0.2;
  context.fillRect(...inside);
  if (hasWalls) {
    const outside = box(x - 1, y - 1, wide + 2, tall + 2);
    context.globalAlpha = 0.55;
    context.beginPath();
    context.rect(...outside);
    context.rect(...inside);
    context.fill('evenodd');
    context.globalAlpha = 1;
    context.strokeRect(...outside);
    const same = told?.order.size?.wide === wide && told.order.size.tall === tall;
    if (told?.hatch && same) {
      const { x: hatch, y: between } = { x: told.hatch.x + x - told.order.x, y: told.hatch.y + y - told.order.y };
      context.globalAlpha = 0.55;
      context.fillRect(...box(x, between, wide, 1));
      context.globalAlpha = 1;
      context.fillStyle = '#17130f';
      context.fillRect(...box(hatch, between, 1, 1));
      context.strokeStyle = '#ffffff';
      context.strokeRect(...box(hatch, between, 1, 1));
    }
    if (told?.door && same) {
      const { door } = THINGS;
      const at = box(told.door.x + x - told.order.x, told.door.y + y - told.order.y - door.tall + 1, door.wide, door.tall);
      context.fillStyle = '#17130f';
      context.fillRect(...at);
      context.strokeStyle = '#ffffff';
      context.strokeRect(...at);
    }
  }
  context.globalAlpha = 1;
  if (!hasWalls) context.strokeRect(...inside);
  context.restore();
}
