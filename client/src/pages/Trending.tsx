import { useEffect, useState } from 'react';
import { api, errText } from '../api';
import type { Leaderboard, Post, UserBrief } from '../types';
import type { PageProps } from '../pageProps';
import { PostCard } from '../PostCard';
import { Avatar, Button, Card, Empty, SectionTitle, Spinner, useToast } from '../ui';

export function TrendingPage({ me, version, bump, navigate }: PageProps) {
  const toast = useToast();
  const [posts, setPosts] = useState<Post[] | null>(null);
  const [people, setPeople] = useState<UserBrief[]>([]);
  const [board, setBoard] = useState<Leaderboard | null>(null);

  useEffect(() => {
    let alive = true;
    (async () => {
      try {
        const [t, p, b] = await Promise.all([
          api.trending(8),
          api.popular(5),
          api.leaderboardPosts('desc'),
        ]);
        if (!alive) return;
        setPosts(t.posts);
        setPeople(p.users);
        setBoard(b);
      } catch (e) {
        if (alive) {
          toast(errText(e), 'err');
          setPosts([]);
        }
      }
    })();
    return () => {
      alive = false;
    };
  }, [version, toast]);

  if (posts === null) return <Spinner label="Ranking posts" />;

  return (
    <>
      <SectionTitle hint="max heap">Trending now</SectionTitle>

      {posts.length === 0 ? (
        <Card>
          <Empty
            title="Nothing is trending yet"
            body="Posts gain rank from likes and comments. Publish something and it will show up here."
            action={<Button variant="ghost" onClick={() => navigate('/')}>Go to feed</Button>}
          />
        </Card>
      ) : (
        <div className="stack">
          {posts.map(p => (
            <PostCard key={p.id} post={p} viewer={me} onChanged={bump} onOpenUser={h => navigate(`/u/${h}`)} />
          ))}
        </div>
      )}

      <div className="two-col">
        <div className="col-main">
          <SectionTitle hint={board ? `bubble sort · ${board.passes} passes` : 'bubble sort'}>
            Most liked posts
          </SectionTitle>
          <Card>
            {!board || board.rows.length === 0 ? (
              <p className="muted small">No posts to rank yet.</p>
            ) : (
              <ol className="ranked">
                {board.rows.slice(0, 6).map((row, i) => (
                  <li key={row.post?.id ?? i}>
                    <span className="rank">{i + 1}</span>
                    <div className="ranked-body">
                      <p>{row.post?.content.slice(0, 90)}</p>
                      <p className="muted small">
                        @{row.post?.author.handle} · {row.score} likes
                      </p>
                    </div>
                    <Button
                      variant="quiet"
                      size="sm"
                      onClick={() => row.post && navigate(`/u/${row.post.author.handle}`)}
                    >
                      Open
                    </Button>
                  </li>
                ))}
              </ol>
            )}
          </Card>
        </div>

        <div className="col-side">
          <Card>
            <SectionTitle hint="max heap">Most connected</SectionTitle>
            {people.length === 0 ? (
              <p className="muted small">Nobody has friends yet.</p>
            ) : (
              <ul className="people">
                {people.map((u, i) => (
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
        </div>
      </div>
    </>
  );
}
