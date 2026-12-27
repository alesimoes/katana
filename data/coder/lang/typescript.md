# TypeScript
checked: NOT compiled here (no tsc, and Node.js 20 does not run .ts files, 2026-12-27); tools/tooltest/langguide.sh checks the examples where tsc exists

## card
- strict mode; no any and no "as" to silence an error: use unknown and narrow with typeof, in, or a type guard.
- States as a discriminated union ({ kind: "ok", ... } | { kind: "error", ... }) with a never check in the default case.
- Types vanish at run time: validate JSON, env and user input. import type for types.
- Check: npx tsc --noEmit (the build or the test runner may not check types), then npm test. The JavaScript guide also applies.

## idioms
- Annotate parameters and exported results; let the compiler infer the rest.
- unknown in catch (e): if (e instanceof Error). satisfies checks a value and keeps its precise type.
- as const for literal tables; type Name = (typeof NAMES)[number]. Prefer string unions to enum.
- Derive types: Pick, Omit, Partial, Record, ReturnType, Awaited, instead of repeating fields.
- readonly T[] for parameters that are not changed. Generics only when a type links two places.
- Recommended new tsconfig: "strict": true, "noUncheckedIndexedAccess": true, "module": "nodenext", "target": "es2023", "verbatimModuleSyntax": true.

## mistakes
- JSON.parse(x) as User proves nothing: write isUser(v: unknown): v is User, or use the schema library of the project.
- x! hides a null that will fail later. Handle the case.
- Object.keys(o) is string[]; arr[i] may be undefined even when the type does not say it (noUncheckedIndexedAccess).
- { a?: string } accepts absent; with exactOptionalPropertyTypes it does not accept undefined.
- Importing a type without type under verbatimModuleSyntax, or in Node type stripping, fails at run time.
- Relative imports under nodenext use the output name: import { f } from "./f.js", also when the file is f.ts. Node running .ts directly wants "./f.ts" and allowImportingTsExtensions.
- Node.js runs .ts without flags since 22.18 and 23.6, but only erasable syntax: no enum, no parameter properties, no namespaces with values, no .tsx; and it does not check types.
- Function, Object and {} as types accept almost anything.

## memory
- As in JavaScript. using x = resource (5.2) calls Symbol.dispose at the end of the scope, where the run time supports it.

## concurrency
- As in JavaScript. Turn on the lint rule @typescript-eslint/no-floating-promises: it finds a missing await.
- Promise.all keeps tuple types: const [a, b] = await Promise.all([f(), g()]).

## check
- npx tsc --noEmit -p . ; one file: npx -p typescript tsc --noEmit --strict --target es2023 --module nodenext x.ts
- npm test; npx eslint .
- install in the project: npm install --save-dev typescript @types/node

## errors
- Read the last indented line of the message: it names the exact property that does not match.
- TS2345 / TS2322 not assignable: fix the value or the declared type; do not cast.
- TS2532 / TS18047 / TS18048 possibly null or undefined: test it before use (narrowing is lost inside callbacks: copy to a const).
- TS7006 implicitly any: annotate the parameter. TS2339 property does not exist: narrow the union first.
- TS2307 cannot find module: npm install, wrong extension, or missing @types/NAME. TS7016: types missing for a JavaScript package.
- TS1484: the import needs type.

## example
Discriminated union, a type guard for outside data and an exhaustive switch.
```typescript run
type Shape =
  | { readonly kind: "circle"; readonly radius: number }
  | { readonly kind: "rect"; readonly width: number; readonly height: number };

function isRecord(v: unknown): v is Record<string, unknown> {
  return typeof v === "object" && v !== null && !Array.isArray(v);
}

export function parseShape(text: string): Shape {
  const v: unknown = JSON.parse(text);
  if (!isRecord(v)) throw new TypeError("shape must be an object");
  if (v.kind === "circle" && typeof v.radius === "number") {
    return { kind: "circle", radius: v.radius };
  }
  if (v.kind === "rect" && typeof v.width === "number" && typeof v.height === "number") {
    return { kind: "rect", width: v.width, height: v.height };
  }
  throw new TypeError("unknown shape");
}

export function area(s: Shape): number {
  switch (s.kind) {
    case "circle":
      return Math.PI * s.radius ** 2;
    case "rect":
      return s.width * s.height;
    default: {
      const missing: never = s;
      throw new Error(`unhandled shape ${JSON.stringify(missing)}`);
    }
  }
}

if (area(parseShape('{"kind":"rect","width":2,"height":3}')) !== 6) throw new Error("area");
let failed = false;
try {
  parseShape('{"kind":"circle"}');
} catch (e: unknown) {
  failed = e instanceof TypeError;
}
if (!failed) throw new Error("guard");
```

## sources
https://www.typescriptlang.org/docs/handbook/2/narrowing.html https://www.typescriptlang.org/tsconfig/ https://nodejs.org/api/typescript.html
