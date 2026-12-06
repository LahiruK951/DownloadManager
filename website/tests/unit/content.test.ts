import { describe, expect, it } from "vitest";
import { features } from "@/content/features";
import { downloads } from "@/lib/site";

describe("landing page content", () => {
  it("has features with unique ids and non-empty text", () => {
    expect(features.length).toBeGreaterThan(0);
    expect(new Set(features.map((f) => f.id)).size).toBe(features.length);
    for (const f of features) {
      expect(f.title.trim()).not.toBe("");
      expect(f.body.trim()).not.toBe("");
    }
  });

  it("only links downloads that are marked available", () => {
    expect(new Set(downloads.map((d) => d.id)).size).toBe(downloads.length);
    for (const d of downloads) {
      expect(Boolean(d.href)).toBe(d.status === "available");
    }
  });
});
