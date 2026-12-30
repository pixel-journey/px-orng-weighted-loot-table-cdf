import assert from "node:assert/strict";
import test from "node:test";
import { U32_MAX, rollFromUint32 } from "./loot.ts";

test("a total of 1 never rejects, and a total of 3 rejects only the last uint32", () => {
  assert.equal(rollFromUint32(0n, 1), 0);
  assert.equal(rollFromUint32(U32_MAX, 1), 0);
  assert.equal(rollFromUint32(4294967294n, 3), 2);
  assert.equal(rollFromUint32(4294967295n, 3), "reject");
});
