import { useEffect, useState } from 'react';
import { api, errText, mediaUrl } from '../api';
import type { Profile } from '../types';
import { PostCard } from '../PostCard';
import { Avatar, Button, Card, Chip, Empty, Field, SectionTitle, Spinner, fullDate, useToast } from '../ui';
import type { PageProps } from '../pageProps';

export function ProfilePage({ handle, me, version, bump, navigate }: PageProps & { handle: string }) {
  const toast = useToast();
  const [data, setData] = useState<Profile | null>(null);
  const [loading, setLoading] = useState(true);
  const [missing, setMissing] = useState(false);
  const [editing, setEditing] = useState(false);
  const [name, setName] = useState('');
  const [bio, setBio] = useState('');
  const [busy, setBusy] = useState(false);

  useEffect(() => {
    let alive = true;
    setLoading(true);
    setMissing(false);
    setEditing(false);
    (async () => {
      try {
        const p = await api.profile(handle);
        if (!alive) return;
        setData(p);
        setName(p.user.name);
        setBio(p.user.bio);
      } catch (e) {
        if (!alive) return;
        setMissing(true);
        toast(errText(e), 'err');
      } finally {
        if (alive) setLoading(false);
      }
    })();
    return () => {
      alive = false;
    };
  }, [handle, version, toast]);

  async function friendAction() {
    if (!data) return;
    setBusy(true);
    try {
      const u = data.user;
      if (u.isFriend) {
        await api.removeFriend(u.handle);
        toast('Friend removed.');
      } else if (u.outgoing) {
        const pending = data.outgoingRequests[0];
        if (pending) await api.cancelRequest(pending.id);
        toast('Friend request cancelled.');
      } else if (u.incoming) {
        const pending = data.incomingRequests[0];
        if (pending) await api.acceptRequest(pending.id);
        toast('Friend request accepted.');
      } else {
        await api.sendRequest(u.handle);
        toast('Friend request sent.');
      }
      bump();
    } catch (e) {
      toast(errText(e), 'err');
    } finally {
      setBusy(false);
    }
  }

  async function save() {
    if (!data) return;
    setBusy(true);
    try {
      const p = await api.updateMe({
        name: name.trim(),
        bio: bio.trim(),
        email: data.email,
      });
      setData(p);
      setName(p.user.name);
      setBio(p.user.bio);
      setEditing(false);
      toast('Profile updated.');
      bump();
    } catch (e) {
      toast(errText(e), 'err');
    } finally {
      setBusy(false);
    }
  }

  if (loading && !data) return <Spinner label="Loading profile" />;

  if (missing || !data) {
    return (
      <Card>
        <Empty
          title="No such profile"
          body={`@${handle} isn’t in the directory.`}
          action={
            <Button variant="ghost" onClick={() => navigate('/explore')}>
              Browse people
            </Button>
          }
        />
      </Card>
    );
  }

  const user = data.user;
  const isMe = user.isMe;

  return (
    <>
      <Card className="profile-head">
        {mediaUrl(data.cover) ? (
          <div className="profile-cover" style={{ backgroundImage: `url(${mediaUrl(data.cover)})` }} />
        ) : null}
        <div className="profile-top">
          <Avatar user={user} size={88} />
          <div className="profile-id">
            <h1>{user.name}</h1>
            <p className="handle">@{user.handle}</p>
            <div className="profile-chips">
              <Chip tone="accent">{user.friends} friends</Chip>
              <Chip>{user.posts} posts</Chip>
              <Chip>joined {fullDate(data.joined)}</Chip>
              {data.connection ? <Chip tone="warm">{data.connection.degree}° away</Chip> : null}
            </div>
          </div>
          <div className="profile-actions">
            {isMe ? (
              <Button variant="ghost" onClick={() => setEditing(v => !v)}>
                {editing ? 'Cancel' : 'Edit profile'}
              </Button>
            ) : (
              <Button
                variant={user.isFriend || user.outgoing ? 'ghost' : 'primary'}
                onClick={friendAction}
                disabled={busy}
              >
                {user.isFriend
                  ? 'Remove friend'
                  : user.outgoing
                    ? 'Request sent · cancel'
                    : user.incoming
                      ? 'Accept request'
                      : 'Add friend'}
              </Button>
            )}
          </div>
        </div>

        {user.bio ? <p className="profile-bio">{user.bio}</p> : null}

        {editing ? (
          <div className="profile-edit">
            <Field label="Display name">
              <input value={name} onChange={e => setName(e.target.value)} maxLength={40} />
            </Field>
            <Field label="Bio" hint="a line about you">
              <textarea value={bio} onChange={e => setBio(e.target.value)} rows={3} maxLength={240} />
            </Field>
            <div className="profile-edit-actions">
              <Button onClick={save} disabled={busy || !name.trim()}>
                Save changes
              </Button>
            </div>
          </div>
        ) : null}

        {data.connection ? (
          <div className="connection">
            <span className="connection-label">Shortest path · BFS</span>
            <div className="path">
              {data.connection.path.map((h, i) => (
                <span key={`${h}-${i}`} className="path-node">
                  <button className="link" onClick={() => navigate(`/u/${h}`)}>
                    {h}
                  </button>
                  {i < data.connection!.path.length - 1 ? <span className="path-arrow">→</span> : null}
                </span>
              ))}
            </div>
          </div>
        ) : null}
      </Card>

      <div className="two-col">
        <div className="col-main">
          <SectionTitle hint={`${data.posts.length} posts`}>Posts</SectionTitle>
          {data.posts.length === 0 ? (
            <Card>
              <Empty
                title={isMe ? 'You haven’t posted yet' : 'No posts yet'}
                body={isMe ? 'Your posts will appear on your profile and in friends’ feeds.' : undefined}
              />
            </Card>
          ) : (
            <div className="stack">
              {data.posts.map(p => (
                <PostCard
                  key={p.id}
                  post={p}
                  viewer={me}
                  onChanged={bump}
                  onOpenUser={h => navigate(`/u/${h}`)}
                />
              ))}
            </div>
          )}
        </div>

        <div className="col-side">
          <Card>
            <SectionTitle hint="adjacency list">Friends</SectionTitle>
            {data.friends.length === 0 ? (
              <p className="muted small">No friendships yet.</p>
            ) : (
              <ul className="people">
                {data.friends.map(f => (
                  <li key={f.id}>
                    <button className="mini-user" onClick={() => navigate(`/u/${f.handle}`)}>
                      <Avatar user={f} size={36} />
                      <span className="mini-meta">
                        <span className="mini-name">{f.name}</span>
                        <span className="mini-sub">@{f.handle}</span>
                      </span>
                    </button>
                  </li>
                ))}
              </ul>
            )}
          </Card>
        </div>
      </div>
    </>
  );
}
