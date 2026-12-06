import { features } from "@/content/features";
import { downloads, site, type DownloadTarget } from "@/lib/site";

const statusText: Record<DownloadTarget["status"], string> = {
  available: "Download",
  "coming-soon": "Coming soon",
  planned: "Planned",
};

export default function Home() {
  return (
    <main className="mx-auto max-w-5xl px-6">
      <header className="flex items-center gap-3 py-6">
        {/* eslint-disable-next-line @next/next/no-img-element -- tiny static SVG, no optimisation needed */}
        <img src="/icon.svg" alt="" width={32} height={32} />
        <span className="text-lg font-semibold">{site.name}</span>
      </header>

      <section className="py-16 text-center sm:py-24">
        <h1 className="text-4xl font-bold tracking-tight sm:text-5xl">{site.tagline}</h1>
        <p className="mx-auto mt-5 max-w-2xl text-lg text-dim">{site.description}</p>
        <a
          href="#download"
          className="mt-8 inline-block rounded-control bg-accent px-6 py-3 font-medium text-white hover:bg-accent-hover"
        >
          Get FluxDM
        </a>
      </section>

      <section aria-labelledby="features" className="py-12">
        <h2 id="features" className="text-2xl font-semibold">
          What it does
        </h2>
        <ul className="mt-6 grid gap-4 sm:grid-cols-2 lg:grid-cols-3">
          {features.map((f) => (
            <li key={f.id} className="rounded-card border border-line bg-surface p-5">
              <h3 className="font-semibold">{f.title}</h3>
              <p className="mt-2 text-sm text-dim">{f.body}</p>
            </li>
          ))}
        </ul>
      </section>

      <section id="download" aria-labelledby="download-title" className="py-12">
        <h2 id="download-title" className="text-2xl font-semibold">
          Download
        </h2>
        <p className="mt-2 text-dim">Desktop {site.desktopVersion}. Public downloads open soon.</p>
        <ul className="mt-6 grid gap-4 sm:grid-cols-3">
          {downloads.map((d) => (
            <li key={d.id} className="flex flex-col rounded-card border border-line bg-surface p-5">
              <span className="text-sm text-dim">{d.platform}</span>
              <span className="mt-1 font-semibold">{d.label}</span>
              {d.href ? (
                <a
                  href={d.href}
                  className="mt-4 rounded-control bg-accent px-4 py-2 text-center font-medium text-white hover:bg-accent-hover"
                >
                  {statusText[d.status]}
                </a>
              ) : (
                <span className="mt-4 rounded-control bg-surface-alt px-4 py-2 text-center text-sm text-dim">
                  {statusText[d.status]}
                </span>
              )}
            </li>
          ))}
        </ul>
      </section>

      <footer className="border-t border-line py-8 text-sm text-dim">© {new Date().getFullYear()} {site.name}</footer>
    </main>
  );
}
