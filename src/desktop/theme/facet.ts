type Point = [x: number, y: number];
/** A point of an outline and the direction in which the outline goes there. */
type Sample = [x: number, y: number, angle: number];

const lean = 0.16;
const middle = 12;
/** Leaves room for the corners. The layers of an icon have to stay in line, so it is the same for all. */
const scale = 0.93;
const argumentCounts: Record<string, number> = { M: 2, L: 2, H: 1, V: 1, C: 6, S: 4, Q: 4, T: 2, A: 7, Z: 0 };

const mix = (from: number, to: number, part: number) => from + (to - from) * part;
const distance = ([x, y]: readonly number[], [otherX, otherY]: readonly number[]) => Math.hypot(otherX - x, otherY - y);
/** The turn between two directions, from -π to π. */
const turn = (from: number, to: number) => Math.atan2(Math.sin(to - from), Math.cos(to - from));

function* commands(path: string): Generator<[letter: string, values: number[]]> {
    for (const [, letter, rest] of path.matchAll(/([a-z])([^a-z]*)/gi)) {
        const count = argumentCounts[letter.toUpperCase()];
        // The two flags of an arc may have no space after them.
        const number = /[-+]?(?:\d+\.?\d*|\.\d+)(?:e[-+]?\d+)?/iy;
        const values: number[] = [];
        for (let position = 0; position < rest.length;) {
            if (/[\s,]/.test(rest[position])) {
                position++;
            } else if (count === 7 && [3, 4].includes(values.length % 7)) {
                values.push(Number(rest[position++]));
            } else {
                number.lastIndex = position;
                const match = number.exec(rest);
                if (!match) {
                    throw new Error(`Invalid path ${path}`);
                }
                values.push(Number(match[0]));
                position = number.lastIndex;
            }
        }
        if (!count) {
            yield [letter, []];
        }
        for (let index = 0; count && index < values.length; index += count) {
            const next = letter === "M" ? "L" : letter === "m" ? "l" : letter;
            yield [index ? next : letter, values.slice(index, index + count)];
        }
    }
}

function cubic(a: Point, b: Point, c: Point, d: Point): Sample[] {
    const steps = 48;
    return Array.from({ length: steps + 1 }, (_, index) => {
        // The direction is undefined at an end whose control point lies on it.
        const part = Math.min(Math.max(index / steps, 0.001), 0.999);
        const at = (axis: 0 | 1, part: number) => {
            const ab = mix(a[axis], b[axis], part);
            const bc = mix(b[axis], c[axis], part);
            const cd = mix(c[axis], d[axis], part);
            const start = mix(ab, bc, part);
            const end = mix(bc, cd, part);
            return [mix(start, end, part), end - start];
        };
        const [[x], [y]] = [at(0, index / steps), at(1, index / steps)];
        return [x, y, Math.atan2(at(1, part)[1], at(0, part)[1])];
    });
}

function arc(from: Point, to: Point, [rx, ry, rotation, large, sweep]: number[]): Sample[] {
    const tilt = (rotation * Math.PI) / 180;
    const [cos, sin] = [Math.cos(tilt), Math.sin(tilt)];
    const [halfX, halfY] = [(from[0] - to[0]) / 2, (from[1] - to[1]) / 2];
    const [x, y] = [cos * halfX + sin * halfY, cos * halfY - sin * halfX];
    const grow = Math.max(1, Math.hypot(x / rx, y / ry));
    const [width, height] = [Math.abs(rx) * grow, Math.abs(ry) * grow];
    const share = (x / width) ** 2 + (y / height) ** 2;
    const shift = Math.sqrt(Math.max(0, 1 / share - 1)) * (large === sweep ? -1 : 1);
    const [centerX, centerY] = [(shift * width * y) / height, (-shift * height * x) / width];
    const start = Math.atan2((y - centerY) / height, (x - centerX) / width);
    let length = Math.atan2((-y - centerY) / height, (-x - centerX) / width) - start;
    if (sweep && length < 0) {
        length += 2 * Math.PI;
    } else if (!sweep && length > 0) {
        length -= 2 * Math.PI;
    }
    const steps = 48;
    return Array.from({ length: steps + 1 }, (_, index) => {
        const angle = start + (length * index) / steps;
        const [alongX, alongY] = [centerX + width * Math.cos(angle), centerY + height * Math.sin(angle)];
        const [forwardX, forwardY] = [-width * Math.sin(angle) * length, height * Math.cos(angle) * length];
        return [
            cos * alongX - sin * alongY + (from[0] + to[0]) / 2,
            sin * alongX + cos * alongY + (from[1] + to[1]) / 2,
            Math.atan2(sin * forwardX + cos * forwardY, cos * forwardX - sin * forwardY)
        ];
    });
}

/** Where two straight lines along the outline meet. */
function corner([x, y, angle]: Sample, [otherX, otherY, otherAngle]: Sample): Point | undefined {
    const sine = Math.sin(turn(angle, otherAngle));
    if (Math.abs(sine) < 0.05) {
        return;
    }
    const along = ((otherX - x) * Math.sin(otherAngle) - (otherY - y) * Math.cos(otherAngle)) / sine;
    return [x + along * Math.cos(angle), y + along * Math.sin(angle)];
}

/** Replaces a curve by straight lines that touch it. A small curve becomes one corner. */
function facet(curve: Sample[]): Point[] {
    const points: Point[] = [];
    let start = 0;
    while (start < curve.length - 1) {
        // Curves that turn to both sides are handled in parts.
        let end = start + 1;
        let total = turn(curve[start][2], curve[end][2]);
        let length = distance(curve[start], curve[end]);
        while (end < curve.length - 1) {
            const next = turn(curve[end][2], curve[end + 1][2]);
            if (Math.abs(next) > 1e-4 && Math.abs(total) > 1e-4 && next > 0 !== total > 0) {
                break;
            }
            total += next;
            length += distance(curve[end], curve[end + 1]);
            end++;
        }
        const radius = length / Math.max(Math.abs(total), 0.01);
        const isCorner = radius < 2.2 || (radius < 3.6 && Math.abs(total) < 1.7);
        const step = isCorner ? Math.PI / 2 : Math.PI / 4;
        const touching = [curve[start]];
        const facetAt = (angle: number) => Math.floor(angle / step + 1e-6);
        let angle = curve[start][2];
        for (let index = start + 1; index < end; index++) {
            const before = angle;
            angle += turn(before, curve[index][2]);
            // Every shape uses the same directions, so a ring stays equally wide.
            const isNew = facetAt(angle) !== facetAt(before);
            const left = curve[start][2] + total - angle;
            if (isNew && Math.abs(turn(touching.at(-1)![2], angle)) > step / 4 && Math.abs(left) > step / 4) {
                touching.push(curve[index]);
            }
        }
        touching.push(curve[end]);
        for (let index = 1; index < touching.length; index++) {
            const [from, to] = [touching[index - 1], touching[index]];
            const met = corner(from, to);
            // Nearly parallel lines meet too far away.
            if (met && distance(from, met) + distance(met, to) < 2.2 * distance(from, to)) {
                points.push(met);
            }
        }
        points.push([curve[end][0], curve[end][1]]);
        start = end;
    }
    return points;
}

/** The closed outlines of a path without its curves. */
export function outlines(path: string): Point[][] {
    const shapes: Point[][] = [];
    let at: Point = [0, 0];
    let first: Point = [0, 0];
    let control: Point | undefined;
    let previous = "";
    for (const [letter, values] of commands(path)) {
        const kind = letter.toUpperCase();
        const relative = letter !== kind;
        const point = (index: number): Point =>
            relative ? [at[0] + values[index], at[1] + values[index + 1]] : [values[index], values[index + 1]];
        const mirrored = (): Point => (control ? [2 * at[0] - control[0], 2 * at[1] - control[1]] : at);
        if (kind === "Z") {
            at = first;
            previous = kind;
            continue;
        }
        if (kind === "M") {
            at = first = point(0);
            shapes.push([at]);
            previous = kind;
            continue;
        }
        if (previous === "Z") {
            shapes.push([at]);
        }
        let end: Point;
        let added: Point[];
        let nextControl: Point | undefined;
        if (kind === "H" || kind === "V") {
            end =
                kind === "H"
                    ? [values[0] + (relative ? at[0] : 0), at[1]]
                    : [at[0], values[0] + (relative ? at[1] : 0)];
            added = [end];
        } else if (kind === "L") {
            end = point(0);
            added = [end];
        } else if (kind === "A") {
            end = point(5);
            added = distance(at, end) < 1e-6 ? [] : values[0] && values[1] ? facet(arc(at, end, values)) : [end];
        } else if (kind === "C" || kind === "S") {
            const known = kind === "C" ? point(0) : /[CS]/.test(previous) ? mirrored() : at;
            nextControl = point(kind === "C" ? 2 : 0);
            end = point(kind === "C" ? 4 : 2);
            added = facet(cubic(at, known, nextControl, end));
        } else {
            nextControl = kind === "Q" ? point(0) : /[QT]/.test(previous) ? mirrored() : at;
            end = point(kind === "Q" ? 2 : 0);
            const toward = ([x, y]: Point): Point => [mix(x, nextControl![0], 2 / 3), mix(y, nextControl![1], 2 / 3)];
            added = facet(cubic(at, toward(at), toward(end), end));
        }
        shapes.at(-1)!.push(...added);
        at = end;
        control = nextControl;
        previous = kind;
    }
    return shapes.map(simplify).filter(shape => shape.length > 2);
}

/** Drops the points that hardly change the outline. */
function simplify(shape: Point[]): Point[] {
    const points = shape.slice();
    for (let index = 0; index < points.length && points.length > 3;) {
        const [before, point, after] = [-1, 0, 1].map(offset => points.at((index + offset) % points.length)!);
        const [width, height] = [after[0] - before[0], after[1] - before[1]];
        const area = Math.abs(width * (point[1] - before[1]) - height * (point[0] - before[0]));
        const length = Math.hypot(width, height);
        if (
            distance(before, point) < 0.05 ||
            (length > 0.05 && area / length < 0.12 && distance(before, point) < length)
        ) {
            points.splice(index, 1);
            index = Math.max(0, index - 1);
        } else {
            index++;
        }
    }
    return points;
}

function write(shapes: Point[][]) {
    const round = (value: number) => Math.round((middle + (value - middle) * scale) * 10) / 10;
    return shapes
        .map(shape => `M${shape.map(([x, y]) => `${round(x + (middle - y) * lean)} ${round(y)}`).join(" ")}Z`)
        .join("");
}

/** Gives an icon of 24 by 24 straight edges and the lean of the cards. Returns undefined for a picture of another kind. */
export function restyle(svg: string): string | undefined {
    if (
        !svg.includes('viewBox="0 0 24 24"') ||
        /transform=|<use|Gradient|stroke=|fill="(?!none|#000"|#fff")/.test(svg)
    ) {
        return;
    }
    const attribute = (tag: string, name: string) => Number(new RegExp(`\\s${name}="([^"]*)"`).exec(tag)?.[1] ?? 0);
    const plain = svg.replace(/<(circle|rect)(\s[^>]*?)\/?>(?:<\/\1>)?/g, (_, kind: string, tag: string) => {
        const radius = attribute(tag, "r");
        const [x, y, width, height] = ["x", "y", "width", "height"].map(name => attribute(tag, name));
        const path =
            kind === "rect"
                ? `M${x} ${y}h${width}v${height}h${-width}Z`
                : `M${attribute(tag, "cx") - radius} ${attribute(tag, "cy")}a${radius} ${radius} 0 1 1 ${2 * radius} 0a${radius} ${radius} 0 1 1 ${-2 * radius} 0Z`;
        return `<path${tag.replace(/\s(c?[xy]|r[xy]?|width|height)="[^"]*"/g, "")} d="${path}"/>`;
    });
    return plain
        .replace(/ d="([^"]*)"/g, (_, path: string) => ` d="${write(outlines(path))}"`)
        .replace(/\s+/g, " ")
        .replace(/> </g, "><")
        .trim();
}
