/**
 * Features shown on the landing page. The text is written by hand from docs/features.md and
 * desktop/README.md. Nothing is read from those files at build time (repo rule: no shared build inputs).
 */
export type Feature = {
  id: string;
  title: string;
  body: string;
};

export const features: Feature[] = [
  {
    id: "multi-connection",
    title: "Up to 32 connections",
    body: "Files are split into segments that download in parallel and rebalance as they go. Downloads resume after a crash or restart.",
  },
  {
    id: "bittorrent",
    title: "BitTorrent built in",
    body: "Magnet links and .torrent files. Pick the files you want, download in order, seed to a ratio.",
  },
  {
    id: "video",
    title: "Video streams and sites",
    body: "HLS and DASH streams, plus YouTube, Vimeo and similar sites through yt-dlp. Video and audio are merged into one file.",
  },
  {
    id: "traffic",
    title: "Traffic modes and rules",
    body: "Snail, Medium and High limits, switched automatically by day and time. One download can skip the rules when it needs full speed.",
  },
  {
    id: "browser",
    title: "Browser extension",
    body: "Chrome, Edge, Brave and Firefox hand downloads to FluxDM. It also detects streams on the page and can download all links.",
  },
  {
    id: "library",
    title: "Organised library",
    body: "Tags, folders by file type, checksums, archive extraction and an MP3/MP4 converter. Export and import your download list.",
  },
];
