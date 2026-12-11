import { useEffect, useState } from 'react';
import type { FormEvent } from 'react';
import { api, errText } from '../api';
import type { Components, Leaderboard, Post, UserBrief } from '../types';
import { PostCard } from '../PostCard';
import { Avatar, Button, Card, Chip, Empty, SectionTitle, Spinner, useToast } from '../ui';
import type { PageProps } from '../pageProps';

export function ExplorePage({ me, version, bump, navigate }: PageProps) {
  const toast = useToast();
  const initial = new URLSearchParams(window.location.search).get('q') ?? '';

  const [term, setTerm] = useState(initial);
  const [hints, setHints] = useState<UserBrief[]>([]);
  const [userHits, setUserHits] = useState<{ comparisons: number; users: UserBrief[] } | null>(null);
  const [postTerm, setPostTerm] = useState('');
  const [postHits, setPostHits] = useState<{ comparisons: number; posts: Post[] } | null>(null);

  const [directory, setDirectory] = useState<UserBrief[]>([]);
  const [popular, setPopular] = useState<UserBrief[]>([]);
  const [groups, setGroups] = useState<Components | null>(null);
  const [userBoard, setUserBoard] = useState<Leaderboard | null>(null);
  const [postBoard, setPostBoard] = useState<Leaderboard | null>(null);
  const [userOrder, setUserOrder] = useState<'asc' | 'desc'>('desc');
  const [postOrder, setPostOrder] = useState<'asc' | 'desc'>('desc');

  // Trie autocomplete, debounced.
  useEffect(() => {
    const t = term.trim();
    if (!t) {
      setHints([]);
      return;
    }
    const timer = window.setTimeout(() => {
      api
        .autocomplete(t)
        .then(r => setHints(r.users))
        .catch(() => setHints([]));
    }, 160);
    return () => window.clearTimeout(timer);
  }, [term, version]);

  useEffect(() => {
    let alive = true;
    (async () => {
      try {
        const [d, p, c] = await Promise.all([api.directory(), api.popular(5), api.components()]);
        if (!alive) return;
        setDirectory(d.users);
        setPopular(p.users);
        setGroups(c);
      } catch (e) {
        if (alive) toast(errText(e), 'err');
      }
    })();
    return () => {
      alive = false;
    };
  }, [version, toast]);

  useEffect(() => {
    let alive = true;
    (async () => {
      try {
        const [u, p] = await Promise.all([
          api.leaderboardUsers(userOrder),
          api.leaderboardPosts(postOrder),
        ]);
        if (!alive) return;
        setUserBoard(u);
        setPostBoard(p);
      } catch (e) {
        if (alive) toast(errText(e), 'err');
      }
    })();
    return () => {
      alive = false;
    };
  }, [userOrder, postOrder, version, toast]);

  async function searchUsers(e?: FormEvent) {
    e?.preventDefault();
    const q = term.trim();
    if (!q) return;
    try {
      setUserHits(await api.searchUsers(q));
    } catch (err) {
      toast(errText(err), 'err');
    }
  }

  async function searchPosts(e?: FormEvent) {
    e?.preventDefault();
    const q = postTerm.trim();
    if (!q) return;
    try {
      setPostHits(await api.searchPosts(q));
    } catch (err) {
      toast(errText(err), 'err');
    }
  }

  useEffect(() => {
    if (initial.trim()) void searchUsers();
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, []);

  async function addFriend(handle: string) {
    try {
      await api.addFriend(handle);
      toast(`You and @${handle} are now friends.`);
      bump();
    } catch (e) {
      toast(errText(e), 'err');
    }
  }

  return (
    <>
      <Card>
        <SectionTitle hint="hash table + linear search">Find people</SectionTitle>
        <form className="search-row" onSubmit={searchUsers}>
          <input
            value={term}
            onChange={e => setTerm(e.target.value)}
            placeholder="Search by name or username…"
            aria-label="Search people"
          />
          <Button type="submit" disabled={!term.trim()}>
            Search
          </Button>
        </form>

        {hints.length > 0 ? (
          <div className="hint-row">
            <span className="hint-label">trie</span>
            {hints.map(h => (
              <button key={h.id} className="hint-pill" onClick={() => navigate(`/u/${h.handle}`)}>
                @{h.handle}
              </button>
            ))}
          </div>
        ) : null}

        {userHits ? (
          <div className="results">
            <p className="muted small">
              {userHits.users.length} match(es) · {userHits.comparisons} comparisons
            </p>
            {userHits.users.length === 0 ? (
              <Empty title="Nobody matched" body="Try a shorter or different spelling." />
            ) : (
              <ul className="people">
                {userHits.users.map(u => (
                  <li key={u.id}>
                    <button className="mini-user" onClick={() => navigate(`/u/${u.handle}`)}>
                      <Avatar user={u} size={38} />
                      <span className="mini-meta">
                        <span className="mini-name">{u.name}</span>
                        <span className="mini-sub">
                          @{u.handle} · {u.friends} friends
                        </span>
                      </span>
                    </button>
                    {u.isMe ? (
                      <Chip>you</Chip>
                    ) : u.isFriend ? (
                      <Chip tone="accent">friend</Chip>
                    ) : (
                      <Button size="sm" variant="ghost" onClick={() => addFriend(u.handle)}>
                        Add
                      </Button>
                    )}
                  </li>
                ))}
              </ul>
            )}
          </div>
        ) : null}
      </Card>

      <Card>
        <SectionTitle hint="linear search">Search posts</SectionTitle>
        <form className="search-row" onSubmit={searchPosts}>
          <input
            value={postTerm}
            onChange={e => setPostTerm(e.target.value)}
            placeholder="Keyword inside post text…"
            aria-label="Search posts"
          />
          <Button type="submit" disabled={!postTerm.trim()}>
            Search
          </Button>
        </form>
        {postHits ? (
          <div className="results">
            <p className="muted small">
              {postHits.posts.length} match(es) · {postHits.comparisons} posts checked
            </p>
            {postHits.posts.length === 0 ? <Empty title="No post contains that word" /> : null}
            <div className="stack">
              {postHits.posts.map(p => (
                <PostCard
                  key={p.id}
                  post={p}
                  viewer={me}
                  onChanged={bump}
                  onOpenUser={h => navigate(`/u/${h}`)}
                />
              ))}
            </div>
          </div>
        ) : null}
      </Card>

      <div className="two-col">
        <div className="col-main">
          <Card>
            <SectionTitle hint="max heap">Most popular</SectionTitle>
            {popular.length === 0 ? (
              <p className="muted small">No users yet.</p>
            ) : (
              <ul className="people">
                {popular.map((u, i) => (
                  <li key={u.id}>
                    <span className="rank">{i + 1}</span>
                    <button className="mini-user" onClick={() => navigate(`/u/${u.handle}`)}>
                      <Avatar user={u} size={36} />
                      <span className="mini-meta">
                        <span className="mini-name">{u.name}</span>
                        <span className="mini-sub">{u.friends} friends</span>
                      </span>
                    </button>
                  </li>
                ))}
              </ul>
            )}
          </Card>

          <Card>
            <SectionTitle hint="BST in-order">Directory, alphabetically</SectionTitle>
            {directory.length === 0 ? (
              <p className="muted small">The directory is empty.</p>
            ) : (
              <div className="directory">
                {directory.map(u => (
                  <button key={u.id} className="dir-item" onClick={() => navigate(`/u/${u.handle}`)}>
                    <Avatar user={u} size={30} />
                    <span>{u.name}</span>
                    <span className="muted small">@{u.handle}</span>
                  </button>
                ))}
              </div>
            )}
          </Card>
        </div>

        <div className="col-side">
          <Card>
            <SectionTitle hint="DFS">Friend groups</SectionTitle>
            {groups === null ? (
              <Spinner />
            ) : (
              <>
                <p className="muted small">{groups.total} connected component(s)</p>
                <ul className="groups">
                  {groups.groups.map((g, i) => (
                    <li key={i}>
                      <div className="group-head">
                        <strong>Group {i + 1}</strong>
                        <span className="muted small">{g.size} people</span>
                      </div>
                      <div className="group-members">
                        {g.members.map(m => (
                          <button
                            key={m.id}
                            className="hint-pill"
                            onClick={() => navigate(`/u/${m.handle}`)}
                            title={m.name}
                          >
                            @{m.handle}
                          </button>
                        ))}
                      </div>
                    </li>
                  ))}
                </ul>
              </>
            )}
          </Card>
        </div>
      </div>

      <div className="two-col">
        <Card>
          <SectionTitle
            hint={userBoard ? `${userBoard.passes} passes · ${userBoard.swaps} swaps` : 'bubble sort'}
          >
            People by friend count
          </SectionTitle>
          <div className="order-toggle">
            <button
              className={userOrder === 'desc' ? 'is-active' : ''}
              onClick={() => setUserOrder('desc')}
            >
              Most first
            </button>
            <button
              className={userOrder === 'asc' ? 'is-active' : ''}
              onClick={() => setUserOrder('asc')}
            >
              Fewest first
            </button>
          </div>
          {userBoard ? (
            <ol className="board">
              {userBoard.rows.map(r =>
                r.user ? (
                  <li key={r.user.id}>
                    <button className="mini-user" onClick={() => navigate(`/u/${r.user!.handle}`)}>
                      <Avatar user={r.user} size={30} />
                      <span className="mini-meta">
                        <span className="mini-name">{r.user.name}</span>
                        <span className="mini-sub">@{r.user.handle}</span>
                      </span>
                    </button>
                    <strong className="score">{r.score}</strong>
                  </li>
                ) : null,
              )}
            </ol>
          ) : (
            <Spinner />
          )}
        </Card>

        <Card>
          <SectionTitle
            hint={postBoard ? `${postBoard.passes} passes · ${postBoard.swaps} swaps` : 'bubble sort'}
          >
            Posts by likes
          </SectionTitle>
          <div className="order-toggle">
            <button
              className={postOrder === 'desc' ? 'is-active' : ''}
              onClick={() => setPostOrder('desc')}
            >
              Most liked
            </button>
            <button
              className={postOrder === 'asc' ? 'is-active' : ''}
              onClick={() => setPostOrder('asc')}
            >
              Least liked
            </button>
          </div>
          {postBoard ? (
            <ol className="board">
              {postBoard.rows.map(r =>
                r.post ? (
                  <li key={r.post.id}>
                    <div className="board-post">
                      <button className="link" onClick={() => navigate(`/u/${r.post!.author.handle}`)}>
                        {r.post.author.name}
                      </button>
                      <span className="board-text">{r.post.content}</span>
                    </div>
                    <strong className="score">{r.score}</strong>
                  </li>
                ) : null,
              )}
            </ol>
          ) : (
            <Spinner />
          )}
        </Card>
      </div>
    </>
  );
}
