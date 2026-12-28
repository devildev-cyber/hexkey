import { useMemo } from "react";

const PICTURE = "data:image/svg+xml;charset=utf-8,";

/** What the page shows in words, as written by the drawing program. */
function describe(svg: string): string {
  const page = new DOMParser().parseFromString(svg, "image/svg+xml").documentElement;
  return page.getAttribute("aria-label") ?? "Page of the manual";
}

/** The current page on screen, and all pages when printing. */
export function ManualPages({ pages, current }: { pages: string[]; current: number }) {
  const pictures = useMemo(
    () => pages.map((svg) => ({ source: PICTURE + encodeURIComponent(svg), text: describe(svg) })),
    [pages],
  );
  return (
    <div className="pages">
      {pictures.map(({ source, text }, index) => (
        <img
          key={index}
          src={source}
          alt={text}
          className={index === current ? "page current" : "page"}
        />
      ))}
    </div>
  );
}
