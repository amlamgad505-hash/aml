import { Card, Chip } from '../ui';

/**
 * Public landing page. Shown only when no session cookie is present; the
 * authenticated experience starts at the news feed.
 */
export function LandingPage({ onStart }: { onStart: (mode: 'signup' | 'login') => void }) {
  return (
    <div className="landing">
      <header className="landing-nav">
        <div className="auth-brand">
          <span className="brand-mark">S</span>
          <span className="brand-word">SOCIALY</span>
        </div>
        <div className="landing-nav-actions">
          <button className="btn btn-quiet btn-sm" onClick={() => onStart('login')}>
            Sign in
          </button>
          <button className="btn btn-primary btn-sm" onClick={() => onStart('signup')}>
            Create account
          </button>
        </div>
      </header>

      <section className="landing-hero">
        <Chip tone="accent">C++17 data structures engine</Chip>
        <h1>
          A social network where
          <br />
          every list, rank and path is
          <br />
          computed from scratch.
        </h1>
        <p className="landing-lede">
          SOCIALY is a full social platform — accounts, profiles, friendships, posts, likes,
          comments and a live news feed — served by a hand-written C++17 core. No STL containers,
          no framework ranking: graphs, heaps, tries, hash tables, BSTs and stacks do the work, and
          every action is stored in a real database.
        </p>
        <div className="landing-cta">
          <button className="btn btn-primary" onClick={() => onStart('signup')}>
            Join SOCIALY
          </button>
          <button className="btn btn-ghost" onClick={() => onStart('login')}>
            I already have an account
          </button>
        </div>
      </section>

      <section className="landing-grid">
        <Card>
          <h3>Feed &amp; trending</h3>
          <p className="muted small">
            A max heap ranks your friends’ posts, trending conversations and the most connected
            people — recomputed on every request.
          </p>
        </Card>
        <Card>
          <h3>Friendships as a graph</h3>
          <p className="muted small">
            Each friendship is an adjacency-list edge. BFS answers degrees of separation, DFS finds
            connected components, and mutual friends drive suggestions.
          </p>
        </Card>
        <Card>
          <h3>Instant search</h3>
          <p className="muted small">
            A trie autocompletes usernames as you type, a hash table resolves handles in constant
            time, and a BST keeps the directory alphabetical.
          </p>
        </Card>
        <Card>
          <h3>Undo with a stack</h3>
          <p className="muted small">
            Likes, comments and friendships push onto a stack, so your last operation can always be
            reversed.
          </p>
        </Card>
      </section>

      <footer className="landing-foot">
        <p className="muted small">
          Built as a university Data Structures project: the original C++17 assignment code is
          preserved and extended into the running application.
        </p>
      </footer>
    </div>
  );
}
