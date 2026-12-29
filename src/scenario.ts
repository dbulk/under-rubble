/** A run of the simulation, kept as a file: everything it takes to play it again, and what it should come to */
import { Ajv } from 'ajv';
import { LONGEST_SIDE, ORDERS, ROLES, TILES, type Order, type OrderKind } from './core.ts';

export interface Scenario {
  /** Any 64 bits, which are too many for a number in JSON, so in digits */
  readonly seed: string
  /** How many, from number 2, are kept busy once it has been played. All that they did before then is in the orders,
   * as is their joining. */
  readonly miners: number
  /** How long it is */
  readonly ticks: number
  /** What it came to. One written by hand can leave it out. */
  readonly hash?: string
  /** Every one given. Any for the same tick are given in this order. */
  readonly orders: readonly Order[]
}

const integer = (minimum: number, maximum: number) => ({ type: 'integer', minimum, maximum });
const tile = integer(-(2 ** 31), 2 ** 31 - 1);
const side = integer(1, LONGEST_SIDE);
const kinds = Object.keys(ORDERS) as OrderKind[];

/** Made from ORDERS, so that a new kind is in it by itself */
export const SCHEMA = {
  type: 'object',
  required: ['seed', 'miners', 'ticks', 'orders'],
  additionalProperties: false,
  properties: {
    seed: { type: 'string', pattern: '^[0-9]{1,20}$' },
    miners: integer(0, 2 ** 32 - 2),
    ticks: integer(1, Number.MAX_SAFE_INTEGER),
    hash: { type: 'string', pattern: '^[0-9a-f]{16}$' },
    orders: {
      type: 'array',
      items: {
        type: 'object',
        required: ['tick', 'kind'],
        additionalProperties: false,
        properties: {
          tick: integer(1, Number.MAX_SAFE_INTEGER),
          person: { ...integer(0, 2 ** 32 - 1), default: 0 },
          kind: { enum: kinds },
          x: { ...tile, default: 0 },
          y: { ...tile, default: 0 },
          material: { enum: TILES.filter(name => name !== 'air') },
          size: { type: 'object', required: ['wide', 'tall'], additionalProperties: false, properties: { wide: side, tall: side } },
          role: { enum: ROLES }
        },
        // The parts a kind doesn't use can be left out
        allOf: kinds.map(kind => ({
          if: { required: ['kind'], properties: { kind: { const: kind } } },
          then: { required: ORDERS[kind].flatMap(part => part === 'tile' ? ['x', 'y'] : [part]) }
        }))
      }
    }
  }
};

const valid = new Ajv({ strictRequired: false }).compile<Scenario>(SCHEMA);

/** Reads a file, or throws an error that says what's wrong with it */
export function readScenario (text: string): Scenario {
  const read: unknown = JSON.parse(text);
  if (!valid(read)) {
    const { instancePath, message, params } = valid.errors![0];
    const choices = 'allowedValues' in params ? `: ${params.allowedValues.join(', ')}` : '';
    throw new Error(`${instancePath || 'It'} ${message}${choices}`);
  }
  if (BigInt(read.seed) >= 2n ** 64n) throw new Error('/seed must be less than 2 to the 64');
  return { ...read, orders: read.orders.map(order => ({ ...order, person: order.person ?? 0, x: order.x ?? 0, y: order.y ?? 0 })) };
}

/** With an order to a line, so that it can be read and compared */
export function writeScenario ({ orders, ...rest }: Scenario): string {
  const start = JSON.stringify(rest, null, 2).slice(0, -2); // without the end, which is a line of its own
  const lines = orders.map(order => `\n    ${JSON.stringify(order)}`).join(',');
  return `${start},\n  "orders": [${lines}${orders.length > 0 ? '\n  ' : ''}]\n}\n`;
}
