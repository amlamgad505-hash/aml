import { useEffect, useState } from 'react';
import type { ChangeEvent } from 'react';
import { api, errText, mediaUrl, uploadImage } from '../api';
import type { Profile } from '../types';
import type { PageProps } from '../pageProps';
import { Avatar, Button, Card, Field, SectionTitle, Spinner, fullDate, useToast } from '../ui';

export function SettingsPage({ me, version, bump, navigate }: PageProps) {
  const toast = useToast();
  const [data, setData] = useState<Profile | null>(null);
  const [name, setName] = useState('');
  const [bio, setBio] = useState('');
  const [email, setEmail] = useState('');
  const [busy, setBusy] = useState(false);
  const [current, setCurrent] = useState('');
  const [next, setNext] = useState('');
  const [pwBusy, setPwBusy] = useState(false);

  useEffect(() => {
    let alive = true;
    (async () => {
      try {
        const p = await api.me();
        if (!alive) return;
        setData(p);
        setName(p.user.name);
        setBio(p.user.bio);
        setEmail(p.email);
      } catch (e) {
        if (alive) toast(errText(e), 'err');
      }
    })();
    return () => {
      alive = false;
    };
  }, [version, toast]);

  async function persist(patch: { name?: string; bio?: string; email?: string; avatar?: number; cover?: number }) {
    setBusy(true);
    try {
      const p = await api.updateMe({
        name: patch.name ?? name,
        bio: patch.bio ?? bio,
        email: patch.email ?? email,
        avatar: patch.avatar,
        cover: patch.cover,
      });
      setData(p);
      setName(p.user.name);
      setBio(p.user.bio);
      setEmail(p.email);
      toast('Saved.');
      bump();
    } catch (e) {
      toast(errText(e), 'err');
    } finally {
      setBusy(false);
    }
  }

  async function pick(kind: 'avatar' | 'cover', e: ChangeEvent<HTMLInputElement>) {
    const file = e.target.files?.[0];
    e.target.value = '';
    if (!file) return;
    setBusy(true);
    try {
      const id = await uploadImage(file);
      await persist({ [kind]: id } as { avatar?: number; cover?: number });
    } catch (err) {
      toast(errText(err), 'err');
      setBusy(false);
    }
  }

  async function changePassword() {
    setPwBusy(true);
    try {
      await api.changePassword(current, next);
      setCurrent('');
      setNext('');
      toast('Password changed.');
    } catch (e) {
      toast(errText(e), 'err');
    } finally {
      setPwBusy(false);
    }
  }

  if (!data) return <Spinner label="Loading your settings" />;

  const avatarSrc = mediaUrl(data.avatar);
  const coverSrc = mediaUrl(data.cover);

  return (
    <>
      <SectionTitle hint="only you can see this page">Settings</SectionTitle>

      <Card>
        <div className="settings-cover" style={coverSrc ? { backgroundImage: `url(${coverSrc})` } : undefined}>
          {!coverSrc ? <span className="muted small">No cover image yet</span> : null}
        </div>
        <div className="settings-id">
          {avatarSrc ? (
            <img className="avatar avatar-img" src={avatarSrc} alt="" width={76} height={76} />
          ) : (
            <Avatar user={data.user} size={76} />
          )}
          <div>
            <strong>@{data.user.handle}</strong>
            <p className="muted small">Joined {fullDate(data.joined)}</p>
          </div>
          <div className="settings-uploads">
            <label className="btn btn-quiet btn-sm">
              Change photo
              <input type="file" accept="image/*" hidden onChange={e => pick('avatar', e)} />
            </label>
            <label className="btn btn-quiet btn-sm">
              Change cover
              <input type="file" accept="image/*" hidden onChange={e => pick('cover', e)} />
            </label>
          </div>
        </div>

        <div className="settings-form">
          <Field label="Display name">
            <input value={name} onChange={e => setName(e.target.value)} maxLength={40} />
          </Field>
          <Field label="Bio" hint="up to 240 characters">
            <textarea value={bio} onChange={e => setBio(e.target.value)} rows={3} maxLength={240} />
          </Field>
          <Field label="Email" hint="used for your account record">
            <input type="email" value={email} onChange={e => setEmail(e.target.value)} required />
          </Field>
          <div className="profile-edit-actions">
            <Button onClick={() => persist({})} disabled={busy || !name.trim() || !email.trim()}>
              {busy ? 'Saving…' : 'Save profile'}
            </Button>
            <Button variant="ghost" onClick={() => navigate(`/u/${me.handle}`)}>
              View my profile
            </Button>
          </div>
        </div>
      </Card>

      <Card>
        <SectionTitle hint="PBKDF2 in the C++ core">Password</SectionTitle>
        <div className="settings-form">
          <Field label="Current password">
            <input
              type="password"
              value={current}
              onChange={e => setCurrent(e.target.value)}
              autoComplete="current-password"
            />
          </Field>
          <Field label="New password" hint="at least 8 characters">
            <input
              type="password"
              value={next}
              onChange={e => setNext(e.target.value)}
              autoComplete="new-password"
              minLength={8}
            />
          </Field>
          <div className="profile-edit-actions">
            <Button onClick={changePassword} disabled={pwBusy || current.length < 8 || next.length < 8}>
              {pwBusy ? 'Updating…' : 'Update password'}
            </Button>
          </div>
        </div>
      </Card>

      <Card>
        <SectionTitle hint="server">Account data</SectionTitle>
        <ul className="kv">
          <li>
            <span>Handle</span>
            <strong>@{data.user.handle}</strong>
          </li>
          <li>
            <span>Friends</span>
            <strong>{data.user.friends}</strong>
          </li>
          <li>
            <span>Posts</span>
            <strong>{data.user.posts}</strong>
          </li>
          <li>
            <span>Undo stack depth</span>
            <strong>{data.undoDepth}</strong>
          </li>
        </ul>
        <p className="muted small">
          Your records live in the C++ core’s SQLite database; the data structures are rebuilt from
          it when the core starts.
        </p>
      </Card>
    </>
  );
}
