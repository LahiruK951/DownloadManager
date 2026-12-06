/** Site-wide names and links, in one place. */
export const site = {
  name: "FluxDM",
  tagline: "Fast, multi-connection downloads",
  description:
    "FluxDM is a free download manager for Windows, with an Android app on the way: multi-connection HTTP, BitTorrent, video streams and a browser extension.",
  /** Desktop release this page describes (desktop/CMakeLists.txt project version). */
  desktopVersion: "0.1.0",
} as const;

export type DownloadTarget = {
  id: string;
  platform: string;
  label: string;
  /** Undefined while there is no public release host. */
  href?: string;
  status: "available" | "coming-soon" | "planned";
};

export const downloads: DownloadTarget[] = [
  { id: "windows-installer", platform: "Windows 10/11", label: "Installer (.exe)", status: "coming-soon" },
  { id: "windows-portable", platform: "Windows 10/11", label: "Portable (.zip)", status: "coming-soon" },
  { id: "android", platform: "Android 9+", label: "App (.apk)", status: "planned" },
];
