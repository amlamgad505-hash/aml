import { useEffect, useState } from 'react';
import { api, errText } from '../api';
import type { Post } from '../types';
import { PostCard } from '../PostCard';
import { Avatar, Button, Card, Empty, Spinner, useToast } from '../ui';
import type { PageProps } from '../pageProps';

export function FeedPage({ me, version, bump, navigate }: PageProps) {
  const toast = useToast();
  const [tab, setTab] = useState<'feed' | 'trending'>('feed');
  const [posts, setPosts] = useState<Post[]>([]);
  const [loading, setLoading] = useState(true);
  const [draft, setDraft] = useState('');
  const [posting, setPosting] = useState(false);

  useEffect(() => {
    let alive = true;
    setLoading(true);
    (async () => {
      try {
        const r = tab === 'feed' ? await api.feed(20) : await api.trending(10);
        if (alive) setPosts(r.posts);
      } catch (e) {
        if (alive) toast(errText(e), 'err');
      } finally {
        if (alive) setLoading(false);
      }
    })();
    return () => {
      alive = false;
    };
  }, [tab, version, toast]);

  async function publish() {
    const body = draft.trim();
    if (!body) return;
    setPosting(true);
    try {
      await api.createPost(body);
      setDraft('');
      toast('Published.');
      bump();
    } catch (e) {
      toast(errText(e), 'err');
    } finally {
      setPosting(false);
    }
  }

  return (
    <>
      <Card className="composer">
        <div className="composer-top">
          <Avatar user={me} size={42} />
          <textarea
            value={draft}
            onChange={e => setDraft(e.target.value)}
            maxLength={600}
            rows={draft ? 3 : 2}
            placeholder={`What's happening, ${me.name.split(' ')[0]}?`}
            aria-label="Write a post"
          />
        </div>
        <div className="composer-foot">
          <span className="counter">{draft.length}/600</span>
          <Button onClick={publish} disabled={posting || !draft.trim()}>
            {posting ? 'Publishing…' : 'Publish'}
          </Button>
        </div>
      </Card>

      <div className="tabs">
        <button className={tab === 'feed' ? 'tab is-active' : 'tab'} onClick={() => setTab('feed')}>
          Your feed
        </button>
        <button
          className={tab === 'trending' ? 'tab is-active' : 'tab'}
          onClick={() => setTab('trending')}
        >
          Trending
        </button>
        <span className="tabs-note">
          {tab === 'feed' ? 'max heap over friends’ posts' : 'max heap by likes × 10 + comments'}
        </span>
      </div>

      {loading ? <Spinner label="Loading posts" /> : null}

      {!loading && posts.length === 0 ? (
        tab === 'feed' ? (
          <Card>
            <Empty
              title="Your feed is quiet"
              body="Add a few friends and their posts will appear here, newest first."
              action={
                <Button variant="ghost" onClick={() => navigate('/network')}>
                  Find people
                </Button>
              }
            />
          </Card>
        ) : (
          <Card>
            <Empty
              title="No posts yet"
              body="Publish the first post and it will rank at the top of trending."
            />
          </Card>
        )
      ) : null}

      <div className="stack">
        {posts.map(p => (
          <PostCard
            key={p.id}
            post={p}
            viewer={me}
            onChanged={bump}
            onOpenUser={h => navigate(`/u/${h}`)}
          />
        ))}
      </div>
    </>
  );
}
