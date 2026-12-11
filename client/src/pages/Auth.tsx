import { useState } from 'react';
import type { FormEvent } from 'react';
import { api, errText } from '../api';
import type { Profile } from '../types';
import { Button, Field, useToast } from '../ui';

export function AuthScreen({
  onAuthed,
  initialMode = 'signup',
  onBack,
}: {
  onAuthed: (profile: Profile) => void;
  initialMode?: 'signup' | 'login';
  onBack?: () => void;
}) {
  const toast = useToast();
  const [mode, setMode] = useState<'signup' | 'login'>(initialMode);
  const [handle, setHandle] = useState('');
  const [name, setName] = useState('');
  const [email, setEmail] = useState('');
  const [password, setPassword] = useState('');
  const [busy, setBusy] = useState(false);
  const [error, setError] = useState('');

  async function submit(e: FormEvent) {
    e.preventDefault();
    setError('');
    setBusy(true);
    try {
      const profile =
        mode === 'signup'
          ? await api.signup(handle.trim(), name.trim(), password, email.trim())
          : await api.login(handle.trim(), password);
      toast(mode === 'signup' ? 'Welcome to SOCIALY.' : 'Signed in.');
      onAuthed(profile);
    } catch (err) {
      setError(errText(err));
    } finally {
      setBusy(false);
    }
  }

  return (
    <div className="auth">
      <div className="auth-visual">
        <div className="auth-brand">
          <span className="brand-mark">S</span>
          <span className="brand-word">SOCIALY</span>
        </div>
        <h1>
          A social network with
          <br />
          real data structures underneath.
        </h1>
        <p className="auth-lede">
          Every feed, friendship and suggestion you see is computed by a hand-written C++17 engine:
          graphs, heaps, tries, hash tables and BSTs — no framework shortcuts.
        </p>
        <ul className="auth-points">
          <li>
            <strong>Graph + BFS</strong>
            <span>degrees of separation between any two people</span>
          </li>
          <li>
            <strong>Max heap</strong>
            <span>feeds, trending posts and popular people</span>
          </li>
          <li>
            <strong>Trie + BST</strong>
            <span>instant username autocomplete and sorted directory</span>
          </li>
          <li>
            <strong>Stack</strong>
            <span>undo your last like, comment or friendship</span>
          </li>
        </ul>
      </div>

      <div className="auth-panel">
        <div className="auth-card">
          {onBack ? (
            <button className="auth-back" onClick={onBack}>
              ← Back
            </button>
          ) : null}

          <div className="auth-tabs">
            <button
              className={mode === 'signup' ? 'auth-tab is-active' : 'auth-tab'}
              onClick={() => {
                setMode('signup');
                setError('');
              }}
            >
              Create account
            </button>
            <button
              className={mode === 'login' ? 'auth-tab is-active' : 'auth-tab'}
              onClick={() => {
                setMode('login');
                setError('');
              }}
            >
              Sign in
            </button>
          </div>

          <form onSubmit={submit} className="auth-form">
            <Field label="Username" hint="letters, numbers, _">
              <input
                value={handle}
                onChange={e => setHandle(e.target.value)}
                placeholder="yourname"
                autoComplete="username"
                maxLength={24}
                required
              />
            </Field>

            {mode === 'signup' ? (
              <>
                <Field label="Display name">
                  <input
                    value={name}
                    onChange={e => setName(e.target.value)}
                    placeholder="Your Name"
                    autoComplete="name"
                    maxLength={40}
                    required
                  />
                </Field>
                <Field label="Email">
                  <input
                    type="email"
                    value={email}
                    onChange={e => setEmail(e.target.value)}
                    placeholder="you@example.com"
                    autoComplete="email"
                    required
                  />
                </Field>
              </>
            ) : null}

            <Field label="Password" hint={mode === 'signup' ? 'at least 8 characters' : undefined}>
              <input
                type="password"
                value={password}
                onChange={e => setPassword(e.target.value)}
                placeholder="••••••••"
                autoComplete={mode === 'signup' ? 'new-password' : 'current-password'}
                minLength={8}
                required
              />
            </Field>

            {error ? (
              <p className="form-error" role="alert">
                {error}
              </p>
            ) : null}

            <Button type="submit" disabled={busy} className="auth-submit">
              {busy ? 'Please wait…' : mode === 'signup' ? 'Create my account' : 'Sign in'}
            </Button>
          </form>

          <p className="auth-note">
            Passwords are salted and hashed with PBKDF2 in the C++ core. Sessions are opaque tokens
            stored in an httpOnly cookie.
          </p>
        </div>
      </div>
    </div>
  );
}
