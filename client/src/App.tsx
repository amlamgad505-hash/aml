import { useCallback, useEffect, useState } from 'react';
import type { ReactNode } from 'react';
import { api, errText } from './api';
import type { Meta, Notification, Profile, Suggestion, UserBrief } from './types';
import { Avatar, Button, Card, SectionTitle, ToastProvider, timeAgo, useToast } from './ui';
import { AuthScreen } from './pages/Auth';
import { FeedPage } from './pages/Feed';
import { ProfilePage } from './pages/Profile';
import { ExplorePage } from './pages/Explore';
import { NetworkPage } from './pages/Network';
import { StructuresPage } from './pages/Structures';
import { LandingPage } from './pages/Landing';
import { SettingsPage } from './pages/Settings';
import { NotificationsPage } from './pages/Notifications';
import { RequestsPage } from './pages/Requests';
import { TrendingPage } from './pages/Trending';

type Route =
  | { name: 'feed' }
  | { name: 'explore' }
  | { name: 'network' }
  | { name: 'trending' }
  | { name: 'requests' }
  | { name: 'notifications' }
  | { name: 'settings' }
  | { name: 'structures' }
  | { name: 'profile'; handle: string };

function parseRoute(pathname: string): Route {
  const clean = pathname.replace(/\/+$/, '') || '/';
  const lower = clean.toLowerCase();
  if (lower.startsWith('/u/')) {
    return { name: 'profile', handle: decodeURIComponent(clean.slice(3)) };
  }
  if (lower === '/explore') return { name: 'explore' };
  if (lower === '/network') return { name: 'network' };
  if (lower === '/trending') return { name: 'trending' };
  if (lower === '/requests') return { name: 'requests' };
  if (lower === '/notifications') return { name: 'notifications' };
  if (lower === '/settings') return { name: 'settings' };
  if (lower === '/structures') return { name: 'structures' };
  return { name: 'feed' };
}

// --------------------------------------------------------------- rail

function SideRail({ version, bump, navigate }: { version: number; bump: () => void; navigate: (p: string) => void }) {
  const toast = useToast();
  const [suggestions, setSuggestions] = useState<Suggestion[]>([]);
  const [popular, setPopular] = useState<UserBrief[]>([]);

  useEffect(() => {
    let alive = true;
    (async () => {
      try {
        const [s, p] = await Promise.all([api.suggestions(4), api.popular(3)]);
        if (!alive) return;
        setSuggestions(s.suggestions);
        setPopular(p.users);
      } catch {
        /* the rail is supplementary; failures are non-fatal */
      }
    })();
    return () => {
      alive = false;
    };
  }, [version]);

  async function addFriend(handle: string) {
    try {
      await api.sendRequest(handle);
      toast(`Friend request sent to @${handle}.`);
      bump();
    } catch (e) {
      toast(errText(e), 'err');
    }
  }

  return (
    <div className="rail-inner">
      <Card className="rail-card">
        <SectionTitle hint="max heap">People to know</SectionTitle>
        {popular.length === 0 ? <p className="muted small">No one here yet.</p> : null}
        <ul className="mini-list">
          {popular.map((u, i) => (
            <li key={u.id}>
              <span className="rank">{i + 1}</span>
              <button className="mini-user" onClick={() => navigate(`/u/${u.handle}`)}>
                <Avatar user={u} size={34} />
                <span className="mini-meta">
                  <span className="mini-name">{u.name}</span>
                  <span className="mini-sub">{u.friends} friends</span>
                </span>
              </button>
            </li>
          ))}
        </ul>
      </Card>

      <Card className="rail-card">
        <SectionTitle hint="graph + heap">Suggestions</SectionTitle>
        {suggestions.length === 0 ? (
          <p className="muted small">Add a few friends to unlock mutual-friend suggestions.</p>
        ) : null}
        <ul className="mini-list">
          {suggestions.map(s => (
            <li key={s.user.id}>
              <button className="mini-user" onClick={() => navigate(`/u/${s.user.handle}`)}>
                <Avatar user={s.user} size={34} />
                <span className="mini-meta">
                  <span className="mini-name">{s.user.name}</span>
                  <span className="mini-sub">{s.mutual} mutual</span>
                </span>
              </button>
              <Button size="sm" variant="ghost" onClick={() => addFriend(s.user.handle)}>
                {s.user.outgoing ? 'Sent' : 'Add'}
              </Button>
            </li>
          ))}
        </ul>
      </Card>

      <Card className="rail-card rail-foot">
        <SectionTitle hint="C++17 core">How it runs</SectionTitle>
        <p className="muted small">
          This interface is React. Every ranking, search and graph query is answered by the native
          C++ core over HTTP.
        </p>
        <Button variant="quiet" size="sm" onClick={() => navigate('/structures')}>
          Inspect the engine →
        </Button>
      </Card>
    </div>
  );
}

// ------------------------------------------------------------- shell

const NAV: { path: string; label: string; icon: string; route: Route['name'] }[] = [
  { path: '/', label: 'Home feed', icon: '⌂', route: 'feed' },
  { path: '/explore', label: 'Search & explore', icon: '◈', route: 'explore' },
  { path: '/network', label: 'My network', icon: '◇', route: 'network' },
  { path: '/requests', label: 'Friend requests', icon: '⇄', route: 'requests' },
  { path: '/trending', label: 'Trending', icon: '▲', route: 'trending' },
  { path: '/notifications', label: 'Notifications', icon: '◔', route: 'notifications' },
  { path: '/structures', label: 'The engine', icon: '⌗', route: 'structures' },
];

function Shell() {
  const toast = useToast();
  const [profile, setProfile] = useState<Profile | null>(null);
  const [meta, setMeta] = useState<Meta | null>(null);
  const [booting, setBooting] = useState(true);
  const [version, setVersion] = useState(0);
  const [route, setRoute] = useState<Route>(() => parseRoute(window.location.pathname));
  const [authMode, setAuthMode] = useState<'signup' | 'login' | null>(null);

  const [query, setQuery] = useState('');
  const [hints, setHints] = useState<UserBrief[]>([]);
  const [notes, setNotes] = useState<Notification[] | null>(null);
  const [notesOpen, setNotesOpen] = useState(false);
  const [menuOpen, setMenuOpen] = useState(false);
  const [undoBusy, setUndoBusy] = useState(false);

  const navigate = useCallback((path: string) => {
    const current = window.location.pathname + window.location.search;
    if (path !== current) window.history.pushState({}, '', path);
    setRoute(parseRoute(path.split('?')[0]));
    setMenuOpen(false);
    setNotesOpen(false);
    window.scrollTo({ top: 0, behavior: 'smooth' });
  }, []);

  useEffect(() => {
    const onPop = () => setRoute(parseRoute(window.location.pathname));
    window.addEventListener('popstate', onPop);
    return () => window.removeEventListener('popstate', onPop);
  }, []);

  const reload = useCallback(async () => {
    try {
      setMeta(await api.meta());
    } catch {
      /* surfaced through the session probe below */
    }
    try {
      setProfile(await api.me());
    } catch {
      setProfile(null);
    }
  }, []);

  useEffect(() => {
    let alive = true;
    (async () => {
      await reload();
      if (alive) setBooting(false);
    })();
    return () => {
      alive = false;
    };
  }, [reload]);

  const bump = useCallback(() => setVersion(v => v + 1), []);

  useEffect(() => {
    if (version > 0) void reload();
  }, [version, reload]);

  // Trie-backed autocomplete for the header search.
  useEffect(() => {
    const term = query.trim();
    if (!term) {
      setHints([]);
      return;
    }
    const timer = window.setTimeout(() => {
      api
        .autocomplete(term)
        .then(r => setHints(r.users.slice(0, 6)))
        .catch(() => setHints([]));
    }, 150);
    return () => window.clearTimeout(timer);
  }, [query, version]);

  async function runUndo() {
    setUndoBusy(true);
    try {
      const r = await api.undo();
      toast(r.message);
      bump();
    } catch (e) {
      toast(errText(e), 'err');
    } finally {
      setUndoBusy(false);
    }
  }

  async function toggleNotes() {
    const next = !notesOpen;
    setNotesOpen(next);
    setMenuOpen(false);
    if (!next) return;
    try {
      const r = await api.notifications();
      setNotes(r.notifications);
    } catch (e) {
      toast(errText(e), 'err');
      setNotes([]);
    }
  }

  async function signOut() {
    try {
      await api.logout();
    } catch {
      /* the cookie is cleared server-side even if the call races */
    }
    setProfile(null);
    setMenuOpen(false);
    setNotes(null);
    setAuthMode(null);
    navigate('/');
  }

  if (booting) {
    return (
      <div className="boot">
        <span className="spinner" />
        <p>Connecting to the C++ core…</p>
      </div>
    );
  }

  if (!profile) {
    if (!authMode) {
      return <LandingPage onStart={mode => setAuthMode(mode)} />;
    }
    return (
      <AuthScreen
        initialMode={authMode}
        onBack={() => setAuthMode(null)}
        onAuthed={p => {
          setProfile(p);
          setAuthMode(null);
          bump();
          navigate('/');
        }}
      />
    );
  }

  const me = profile.user;
  const undoDepth = meta?.undoDepth ?? profile.undoDepth;
  const pending = profile.incomingRequests?.length ?? 0;

  let content: ReactNode;
  if (route.name === 'explore') {
    content = <ExplorePage me={me} version={version} bump={bump} navigate={navigate} />;
  } else if (route.name === 'network') {
    content = <NetworkPage me={me} version={version} bump={bump} navigate={navigate} />;
  } else if (route.name === 'trending') {
    content = <TrendingPage me={me} version={version} bump={bump} navigate={navigate} />;
  } else if (route.name === 'requests') {
    content = <RequestsPage me={me} version={version} bump={bump} navigate={navigate} />;
  } else if (route.name === 'notifications') {
    content = <NotificationsPage me={me} version={version} bump={bump} navigate={navigate} />;
  } else if (route.name === 'settings') {
    content = <SettingsPage me={me} version={version} bump={bump} navigate={navigate} />;
  } else if (route.name === 'structures') {
    content = <StructuresPage me={me} version={version} bump={bump} navigate={navigate} />;
  } else if (route.name === 'profile') {
    content = <ProfilePage handle={route.handle} me={me} version={version} bump={bump} navigate={navigate} />;
  } else {
    content = <FeedPage me={me} version={version} bump={bump} navigate={navigate} />;
  }

  return (
    <div className="app">
      <header className="topbar">
        <div className="topbar-inner">
          <button className="brand" onClick={() => navigate('/')} aria-label="SOCIALY home">
            <span className="brand-mark">S</span>
            <span className="brand-word">SOCIALY</span>
          </button>

          <div className="search">
            <input
              value={query}
              onChange={e => setQuery(e.target.value)}
              onKeyDown={e => {
                if (e.key === 'Enter') {
                  const term = query.trim();
                  setQuery('');
                  setHints([]);
                  navigate(term ? `/explore?q=${encodeURIComponent(term)}` : '/explore');
                }
              }}
              placeholder="Search people…"
              aria-label="Search people"
            />
            {hints.length > 0 ? (
              <ul className="search-pop">
                {hints.map(h => (
                  <li key={h.id}>
                    <button
                      onClick={() => {
                        setQuery('');
                        setHints([]);
                        navigate(`/u/${h.handle}`);
                      }}
                    >
                      <Avatar user={h} size={30} />
                      <span className="mini-meta">
                        <span className="mini-name">{h.name}</span>
                        <span className="mini-sub">@{h.handle}</span>
                      </span>
                      <span className="pop-tag">trie</span>
                    </button>
                  </li>
                ))}
              </ul>
            ) : null}
          </div>

          <div className="topbar-right">
            <Button
              variant="ghost"
              size="sm"
              onClick={runUndo}
              disabled={undoBusy || undoDepth === 0}
              title="Undo your last like, comment or friendship (Stack)"
            >
              Undo{undoDepth > 0 ? ` · ${undoDepth}` : ''}
            </Button>
            <button className="icon-btn" onClick={toggleNotes} aria-label="Notifications" aria-expanded={notesOpen}>
              ◔
              {notes && notes.length > 0 ? <span className="badge">{notes.length}</span> : null}
            </button>
            <button className="me-btn" onClick={() => setMenuOpen(v => !v)} aria-label="Account menu">
              <Avatar user={me} size={34} />
            </button>
          </div>
        </div>

        {notesOpen ? (
          <div className="notes-pop">
            <div className="pop-head">
              <strong>Notifications</strong>
              <span className="pop-tag">queue</span>
            </div>
            {notes === null ? (
              <p className="muted small">Loading…</p>
            ) : notes.length === 0 ? (
              <p className="muted small">Nothing new. Add friends and their activity lands here.</p>
            ) : (
              <ul>
                {notes.map((n, i) => (
                  <li key={`${n.type}-${n.post}-${n.at}-${i}`}>
                    <Avatar user={n.actor} size={30} />
                    <span className="mini-meta">
                      <span className="mini-name">{n.text}</span>
                      <span className="mini-sub">{timeAgo(n.at)} ago</span>
                    </span>
                  </li>
                ))}
              </ul>
            )}
            <Button variant="quiet" size="sm" onClick={() => navigate('/notifications')}>
              Open all notifications
            </Button>
          </div>
        ) : null}

        {menuOpen ? (
          <div className="menu">
            <button className="menu-me" onClick={() => navigate(`/u/${me.handle}`)}>
              <Avatar user={me} size={38} />
              <span className="mini-meta">
                <span className="mini-name">{me.name}</span>
                <span className="mini-sub">@{me.handle}</span>
              </span>
            </button>
            <button onClick={() => navigate(`/u/${me.handle}`)}>My profile</button>
            <button onClick={() => navigate('/network')}>My network</button>
            <button onClick={() => navigate('/requests')}>
              Friend requests{pending > 0 ? ` · ${pending}` : ''}
            </button>
            <button onClick={() => navigate('/settings')}>Settings</button>
            <button onClick={() => navigate('/structures')}>The engine</button>
            <button className="danger" onClick={signOut}>
              Sign out
            </button>
          </div>
        ) : null}
      </header>

      <div className="layout">
        <nav className="sidenav" aria-label="Primary">
          <button
            className={`nav-item${route.name === 'profile' && route.handle.toLowerCase() === me.handle ? ' is-active' : ''}`}
            onClick={() => navigate(`/u/${me.handle}`)}
          >
            <span className="nav-ico">◎</span>
            <span>
              <span className="nav-label">My profile</span>
              <span className="nav-sub">@{me.handle}</span>
            </span>
          </button>
          {NAV.map(item => (
            <button
              key={item.path}
              className={`nav-item${route.name === item.route ? ' is-active' : ''}`}
              onClick={() => navigate(item.path)}
            >
              <span className="nav-ico">{item.icon}</span>
              <span className="nav-label">
                {item.label}
                {item.route === 'requests' && pending > 0 ? <span className="nav-badge">{pending}</span> : null}
              </span>
            </button>
          ))}
          <button
            className={`nav-item${route.name === 'settings' ? ' is-active' : ''}`}
            onClick={() => navigate('/settings')}
          >
            <span className="nav-ico">⚙</span>
            <span className="nav-label">Settings</span>
          </button>

          <div className="nav-card">
            <p className="nav-card-title">Your network</p>
            <div className="nav-stats">
              <div>
                <strong>{me.friends}</strong>
                <span>friends</span>
              </div>
              <div>
                <strong>{me.posts}</strong>
                <span>posts</span>
              </div>
            </div>
            {meta ? (
              <p className="nav-card-foot">
                {meta.stats.users} people · {meta.stats.friendships} friendships
              </p>
            ) : null}
          </div>
        </nav>

        <main className="main" key={`${route.name}-${route.name === 'profile' ? route.handle : ''}-${version}`}>
          {content}
        </main>

        <aside className="rail">
          <SideRail version={version} bump={bump} navigate={navigate} />
        </aside>
      </div>
    </div>
  );
}

export default function App() {
  return (
    <ToastProvider>
      <Shell />
    </ToastProvider>
  );
}
