import { useEffect, useState } from 'react';
import { api, errText } from '../api';
import type { FriendRequest } from '../types';
import type { PageProps } from '../pageProps';
import { Avatar, Button, Card, Empty, SectionTitle, Spinner, timeAgo, useToast } from '../ui';

export function RequestsPage({ version, bump, navigate }: PageProps) {
  const toast = useToast();
  const [incoming, setIncoming] = useState<FriendRequest[] | null>(null);
  const [outgoing, setOutgoing] = useState<FriendRequest[]>([]);
  const [busy, setBusy] = useState(0);

  useEffect(() => {
    let alive = true;
    (async () => {
      try {
        const r = await api.friendRequests();
        if (!alive) return;
        setIncoming(r.incoming);
        setOutgoing(r.outgoing);
      } catch (e) {
        if (alive) {
          toast(errText(e), 'err');
          setIncoming([]);
        }
      }
    })();
    return () => {
      alive = false;
    };
  }, [version, toast]);

  async function act(id: number, kind: 'accept' | 'reject' | 'cancel') {
    setBusy(id);
    try {
      if (kind === 'accept') {
        await api.acceptRequest(id);
        toast('Friend request accepted.');
      } else if (kind === 'reject') {
        await api.rejectRequest(id);
        toast('Request rejected.');
      } else {
        await api.cancelRequest(id);
        toast('Request cancelled.');
      }
      bump();
    } catch (e) {
      toast(errText(e), 'err');
    } finally {
      setBusy(0);
    }
  }

  if (incoming === null) return <Spinner label="Loading friend requests" />;

  return (
    <>
      <SectionTitle hint="queue">Friend requests</SectionTitle>

      <Card>
        <SectionTitle hint={`${incoming.length} waiting`}>Incoming</SectionTitle>
        {incoming.length === 0 ? (
          <Empty
            title="No pending requests"
            body="When somebody asks to be friends, their request waits here."
            action={
              <Button variant="ghost" onClick={() => navigate('/explore')}>
                Find people
              </Button>
            }
          />
        ) : (
          <ul className="people">
            {incoming.map(r => (
              <li key={r.id}>
                <button className="mini-user" onClick={() => navigate(`/u/${r.user.handle}`)}>
                  <Avatar user={r.user} size={40} />
                  <span className="mini-meta">
                    <span className="mini-name">{r.user.name}</span>
                    <span className="mini-sub">
                      @{r.user.handle} · {timeAgo(r.at)} ago
                    </span>
                  </span>
                </button>
                <div className="row-actions">
                  <Button size="sm" onClick={() => act(r.id, 'accept')} disabled={busy === r.id}>
                    Accept
                  </Button>
                  <Button size="sm" variant="ghost" onClick={() => act(r.id, 'reject')} disabled={busy === r.id}>
                    Reject
                  </Button>
                </div>
              </li>
            ))}
          </ul>
        )}
      </Card>

      <Card>
        <SectionTitle hint={`${outgoing.length} sent`}>Sent</SectionTitle>
        {outgoing.length === 0 ? (
          <p className="muted small">You have not sent any pending requests.</p>
        ) : (
          <ul className="people">
            {outgoing.map(r => (
              <li key={r.id}>
                <button className="mini-user" onClick={() => navigate(`/u/${r.user.handle}`)}>
                  <Avatar user={r.user} size={40} />
                  <span className="mini-meta">
                    <span className="mini-name">{r.user.name}</span>
                    <span className="mini-sub">
                      @{r.user.handle} · sent {timeAgo(r.at)} ago
                    </span>
                  </span>
                </button>
                <div className="row-actions">
                  <Button size="sm" variant="ghost" onClick={() => act(r.id, 'cancel')} disabled={busy === r.id}>
                    Cancel
                  </Button>
                </div>
              </li>
            ))}
          </ul>
        )}
      </Card>
    </>
  );
}
