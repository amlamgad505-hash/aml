import { useEffect, useState } from 'react';
import { api, errText } from '../api';
import type { Degrees, Suggestion, UserBrief } from '../types';
import { Avatar, Button, Card, Chip, Empty, SectionTitle, Spinner, useToast } from '../ui';
import type { PageProps } from '../pageProps';

export function NetworkPage({ me, version, bump, navigate }: PageProps) {
  const toast = useToast();
  const [friends, setFriends] = useState<UserBrief[] | null>(null);
  const [suggestions, setSuggestions] = useState<Suggestion[] | null>(null);
  const [directory, setDirectory] = useState<UserBrief[]>([]);
  const [from, setFrom] = useState('');
  const [to, setTo] = useState('');
  const [result, setResult] = useState<Degrees | null>(null);
  const [busy, setBusy] = useState(false);

  useEffect(() => {
    let alive = true;
    (async () => {
      try {
        const [f, s, d] = await Promise.all([api.friends(me.handle), api.suggestions(6), api.directory()]);
        if (!alive) return;
        setFriends(f.friends);
        setSuggestions(s.suggestions);
        setDirectory(d.users);
        setFrom(me.handle);
        const other = d.users.find(u => u.handle !== me.handle);
        if (other) setTo(other.handle);
      } catch (e) {
        if (alive) toast(errText(e), 'err');
      }
    })();
    return () => {
      alive = false;
    };
  }, [me.handle, version, toast]);

  async function addFriend(handle: string) {
    try {
      await api.addFriend(handle);
      toast(`You and @${handle} are now friends.`);
      bump();
    } catch (e) {
      toast(errText(e), 'err');
    }
  }

  async function removeFriend(handle: string) {
    try {
      await api.removeFriend(handle);
      toast(`@${handle} removed from your friends.`);
      bump();
    } catch (e) {
      toast(errText(e), 'err');
    }
  }

  async function runDegrees() {
    if (!from || !to) return;
    setBusy(true);
    try {
      setResult(await api.degrees(from, to));
    } catch (e) {
      toast(errText(e), 'err');
    } finally {
      setBusy(false);
    }
  }

  return (
    <>
      <Card>
        <SectionTitle hint="BFS queue + parent array">Degrees of separation</SectionTitle>
        <p className="muted small">
          Breadth-first search over the friendship graph finds the shortest chain between two people.
        </p>
        <div className="degree-row">
          <label>
            <span className="field-label">From</span>
            <select value={from} onChange={e => setFrom(e.target.value)}>
              {directory.map(u => (
                <option key={u.id} value={u.handle}>
                  @{u.handle}
                </option>
              ))}
            </select>
          </label>
          <label>
            <span className="field-label">To</span>
            <select value={to} onChange={e => setTo(e.target.value)}>
              {directory.map(u => (
                <option key={u.id} value={u.handle}>
                  @{u.handle}
                </option>
              ))}
            </select>
          </label>
          <Button onClick={runDegrees} disabled={busy || !from || !to || from === to}>
            {busy ? 'Searching…' : 'Find path'}
          </Button>
        </div>

        {result ? (
          result.connected ? (
            <div className="degree-result">
              <p>
                <strong>{result.steps}</strong> step{result.steps === 1 ? '' : 's'} apart.
              </p>
              <div className="path">
                {result.path.map((h, i) => (
                  <span key={`${h}-${i}`} className="path-node">
                    <button className="link" onClick={() => navigate(`/u/${h}`)}>
                      {h}
                    </button>
                    {i < result.path.length - 1 ? <span className="path-arrow">→</span> : null}
                  </span>
                ))}
              </div>
            </div>
          ) : (
            <p className="muted small">No path: they sit in different connected components.</p>
          )
        ) : null}
      </Card>

      <div className="two-col">
        <div className="col-main">
          <Card>
            <SectionTitle hint="linked list per user">Your friends</SectionTitle>
            {friends === null ? (
              <Spinner />
            ) : friends.length === 0 ? (
              <Empty title="No friends yet" body="Add someone from the suggestions beside this card." />
            ) : (
              <ul className="people">
                {friends.map(f => (
                  <li key={f.id}>
                    <button className="mini-user" onClick={() => navigate(`/u/${f.handle}`)}>
                      <Avatar user={f} size={38} />
                      <span className="mini-meta">
                        <span className="mini-name">{f.name}</span>
                        <span className="mini-sub">
                          @{f.handle} · {f.friends} friends
                        </span>
                      </span>
                    </button>
                    <Button size="sm" variant="ghost" onClick={() => removeFriend(f.handle)}>
                      Remove
                    </Button>
                  </li>
                ))}
              </ul>
            )}
          </Card>
        </div>

        <div className="col-side">
          <Card>
            <SectionTitle hint="mutual friends → max heap">Suggested for you</SectionTitle>
            {suggestions === null ? (
              <Spinner />
            ) : suggestions.length === 0 ? (
              <p className="muted small">
                No suggestions yet — suggestions come from friends of friends.
              </p>
            ) : (
              <ul className="people">
                {suggestions.map(s => (
                  <li key={s.user.id}>
                    <button className="mini-user" onClick={() => navigate(`/u/${s.user.handle}`)}>
                      <Avatar user={s.user} size={36} />
                      <span className="mini-meta">
                        <span className="mini-name">{s.user.name}</span>
                        <span className="mini-sub">{s.mutual} mutual friends</span>
                      </span>
                    </button>
                    <Button size="sm" variant="ghost" onClick={() => addFriend(s.user.handle)}>
                      Add
                    </Button>
                  </li>
                ))}
              </ul>
            )}
          </Card>

          <Card>
            <SectionTitle hint="LIFO">Undo</SectionTitle>
            <p className="muted small">
              The header Undo button pops the most recent friend add/remove, like, comment or edit.
            </p>
            <div className="inline-chips">
              <Chip>friend add</Chip>
              <Chip>friend remove</Chip>
              <Chip>like</Chip>
              <Chip>comment</Chip>
              <Chip>edit</Chip>
            </div>
          </Card>
        </div>
      </div>
    </>
  );
}
