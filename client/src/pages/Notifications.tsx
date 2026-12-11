import { useEffect, useState } from 'react';
import { api, errText } from '../api';
import type { Notification } from '../types';
import type { PageProps } from '../pageProps';
import { Avatar, Button, Card, Empty, SectionTitle, Spinner, fullDate, timeAgo, useToast } from '../ui';

const KIND: Record<number, string> = {
  1: 'friendship',
  2: 'like',
  3: 'comment',
};

export function NotificationsPage({ version, navigate }: PageProps) {
  const toast = useToast();
  const [items, setItems] = useState<Notification[] | null>(null);

  useEffect(() => {
    let alive = true;
    (async () => {
      try {
        const r = await api.notifications();
        if (alive) setItems(r.notifications);
      } catch (e) {
        if (alive) {
          toast(errText(e), 'err');
          setItems([]);
        }
      }
    })();
    return () => {
      alive = false;
    };
  }, [version, toast]);

  if (items === null) return <Spinner label="Loading notifications" />;

  return (
    <>
      <SectionTitle hint="queue">Notifications</SectionTitle>

      {items.length === 0 ? (
        <Card>
          <Empty
            title="Nothing here yet"
            body="When friends like your posts, comment or become friends with you, the events land in this queue."
            action={
              <Button variant="ghost" onClick={() => navigate('/network')}>
                Find people
              </Button>
            }
          />
        </Card>
      ) : (
        <Card>
          <ul className="notes">
            {items.map((n, i) => (
              <li key={n.id ?? `${n.type}-${n.post}-${n.at}-${i}`}>
                <Avatar user={n.actor} size={40} />
                <div className="notes-body">
                  <p>{n.text}</p>
                  <p className="muted small" title={fullDate(n.at)}>
                    {timeAgo(n.at)} ago · {KIND[n.type] ?? 'activity'}
                  </p>
                </div>
                <Button variant="quiet" size="sm" onClick={() => navigate(`/u/${n.actor.handle}`)}>
                  View
                </Button>
              </li>
            ))}
          </ul>
        </Card>
      )}
    </>
  );
}
