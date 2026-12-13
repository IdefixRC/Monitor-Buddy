// Live checks of the settings the Buddy will use: the Finnhub key and ticker,
// and the GitHub user. `fetchFn` is injected (window.fetch in the browser, a
// fake in the tests). Every outcome is a status, never a throw.

const FINNHUB = "https://finnhub.io/api/v1/quote";
const GITHUB = "https://api.github.com/users/";

async function bodyOf(res) {
  try { return await res.json(); } catch { return null; }
}

// -> { status: "ok", price } | { status: "key_rejected" | "ticker_not_found" |
//      "rate_limited" | "network" }
export async function checkStock(fetchFn, ticker, key) {
  let res;
  try {
    res = await fetchFn(`${FINNHUB}?symbol=${encodeURIComponent(ticker)}&token=${encodeURIComponent(key)}`);
  } catch {
    return { status: "network" };
  }
  if (res.status === 401) return { status: "key_rejected" };
  // 403: Finnhub's answer for a symbol the free plan doesn't cover (non-US).
  if (res.status === 403) return { status: "ticker_not_found" };
  if (res.status === 429) return { status: "rate_limited" };
  if (!res.ok) return { status: "network" };
  const body = await bodyOf(res);
  if (body === null) return { status: "network" };
  // Finnhub answers 200 with c = 0 for a symbol it doesn't know.
  if (typeof body.c !== "number" || !(body.c > 0)) return { status: "ticker_not_found" };
  const num = (v) => Number(v) || 0;
  return { status: "ok", price: body.c, open: num(body.o), high: num(body.h), low: num(body.l), ref: num(body.pc) || num(body.o) };
}

// -> { status: "ok", followers, repos } | { status: "not_found" | "rate_limited" | "network" }
export async function checkGithub(fetchFn, user) {
  let res;
  try {
    res = await fetchFn(`${GITHUB}${encodeURIComponent(user)}`);
  } catch {
    return { status: "network" };
  }
  if (res.status === 404) return { status: "not_found" };
  // GitHub's unauthenticated limit answers 403 (or 429).
  if (res.status === 403 || res.status === 429) return { status: "rate_limited" };
  if (!res.ok) return { status: "network" };
  const body = await bodyOf(res);
  if (body === null) return { status: "network" };
  return { status: "ok", followers: body.followers, repos: body.public_repos };
}

// List only repositories owned by the configured user, including private ones
// the token can read, most recently pushed first, without archived ones.
// A full page requires another request.
// -> { status: "ok", repos: [{ name, private, fork, pushedAt }] }
//  | { status: "bad_token" | "forbidden" | "network" | "too_many" }
export async function listGithubRepositories(fetchFn, user, token) {
  const repos = [];
  for (let page = 1; page <= 100; page++) {
    let res;
    try {
      res = await fetchFn(`https://api.github.com/user/repos?affiliation=owner,organization_member&sort=pushed&per_page=100&page=${page}`, {
        headers: { Authorization: `Bearer ${token}`, Accept: "application/vnd.github+json" },
      });
    } catch { return { status: "network" }; }
    if (res.status === 401) return { status: "bad_token" };
    if (res.status === 403 || res.status === 429) return { status: "forbidden" };
    if (!res.ok) return { status: "network" };
    const body = await bodyOf(res);
    if (!Array.isArray(body) || body.some((r) => typeof r?.full_name !== "string" || typeof r?.owner?.login !== "string"))
      return { status: "network" };
    // Archived repositories are read-only: no pushes or new pull requests, so
    // nothing new to count. Forks stay, marked, for the picker to tuck away.
    repos.push(...body
      // The username's own and its organizations' (a fine-grained token made
      // for an organization reaches only that organization's).
      .filter((r) => (r.owner.login.toLowerCase() === user.toLowerCase() || r.owner.type === "Organization") &&
        r.archived !== true)
      .map((r) => ({
        name: r.full_name,
        private: r.private === true,
        fork: r.fork === true,
        pushedAt: typeof r.pushed_at === "string" ? r.pushed_at : null,
      })));
    if (body.length < 100) return { status: "ok", repos };
  }
  return { status: "too_many" };
}

const COINBASE_PRODUCTS = "https://api.exchange.coinbase.com/products/";

// A coin pair such as "SOL-EUR" on one source ("coinbase" needs no key,
// "finnhub" uses the stock key).
// -> { status: "ok", price } | { status: "not_found" | "bad_key" | "network" }
export async function checkCoin(fetchFn, source, pair, key) {
  const finnhub = source === "finnhub";
  const url = finnhub
    ? `${FINNHUB}?symbol=${encodeURIComponent("COINBASE:" + pair)}&token=${encodeURIComponent(key)}`
    : `${COINBASE_PRODUCTS}${encodeURIComponent(pair)}/stats`;
  let res;
  try {
    res = await fetchFn(url);
  } catch {
    return { status: "network" };
  }
  if (res.status === 404) return { status: "not_found" };
  // Finnhub: 401 is a bad key; 403 means the free plan doesn't cover the symbol.
  if (finnhub && res.status === 401) return { status: "bad_key" };
  if (finnhub && res.status === 403) return { status: "not_found" };
  if (res.status === 401 || res.status === 403) return { status: "network" };
  if (!res.ok) return { status: "network" };
  const body = await bodyOf(res);
  if (body === null) return { status: "network" };
  const price = finnhub ? body.c : Number(body.last);
  if (typeof price !== "number" || !(price > 0)) return { status: "not_found" };
  // The same numbers the Buddy keeps, so the preview can draw the real page.
  const num = (v) => Number(v) || 0;
  const open = num(finnhub ? body.o : body.open);
  return {
    status: "ok", price, open,
    high: num(finnhub ? body.h : body.high), low: num(finnhub ? body.l : body.low),
    ref: finnhub ? num(body.pc) || open : open,
  };
}
