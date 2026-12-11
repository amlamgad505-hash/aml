import { useEffect, useState } from 'react';
import { api, errText, mediaUrl } from './api';
import type { Comment, Post, UserBrief } from './types';
import { Avatar, Button, fullDate, timeAgo, useToast } from './ui';

interface Props {
  post: Post;
  viewer: UserBrief;
  onChanged: () => void;
  onOpenUser: (handle: string) => void;
}

export function PostCard({ post, viewer, onChanged, onOpenUser }: Props) {
  const toast = useToast();
  const [likes, setLikes] = useState(post.likes);
  const [liked, setLiked] = useState(post.liked);
  const [count, setCount] = useState(post.comments);
  const [open, setOpen] = useState(false);
  const [comments, setComments] = useState<Comment[]>(post.commentList ?? []);
  const [draft, setDraft] = useState('');
  const [busy, setBusy] = useState(false);
  const [editing, setEditing] = useState(false);
  const [text, setText] = useState(post.content);

  // Re-sync when the parent refetches a fresher copy of this post.
  useEffect(() => {
    setLikes(post.likes);
    setLiked(post.liked);
    setCount(post.comments);
    setText(post.content);
  }, [post.id, post.likes, post.liked, post.comments, post.content]);

  async function loadComments() {
    try {
      const r = await api.comments(post.id);
      setComments(r.comments);
      setCount(r.comments.length);
    } catch (e) {
      toast(errText(e), 'err');
    }
  }

  async function toggleComments() {
    const next = !open;
    setOpen(next);
    if (next) await loadComments();
  }

  async function toggleLike() {
    if (busy) return;
    setBusy(true);
    try {
      const r = liked ? await api.unlike(post.id) : await api.like(post.id);
      setLiked(r.liked);
      setLikes(r.likes);
      onChanged();
    } catch (e) {
      toast(errText(e), 'err');
    } finally {
      setBusy(false);
    }
  }

  async function submitComment() {
    const body = draft.trim();
    if (!body) return;
    setBusy(true);
    try {
      const r = await api.addComment(post.id, body);
      setComments(r.commentList);
      setCount(r.comments);
      setDraft('');
      setOpen(true);
      onChanged();
    } catch (e) {
      toast(errText(e), 'err');
    } finally {
      setBusy(false);
    }
  }

  async function saveEdit() {
    const body = text.trim();
    if (!body) {
      toast('A post cannot be empty.', 'err');
      return;
    }
    setBusy(true);
    try {
      await api.editPost(post.id, body);
      setEditing(false);
      toast('Post updated.');
      onChanged();
    } catch (e) {
      toast(errText(e), 'err');
    } finally {
      setBusy(false);
    }
  }

  async function remove() {
    setBusy(true);
    try {
      await api.deletePost(post.id);
      toast('Post deleted.');
      onChanged();
    } catch (e) {
      toast(errText(e), 'err');
    } finally {
      setBusy(false);
    }
  }

  async function removeComment(id: number) {
    try {
      await api.deleteComment(id);
      await loadComments();
      onChanged();
    } catch (e) {
      toast(errText(e), 'err');
    }
  }

  return (
    <article className="post">
      <header className="post-head">
        <button
          className="avatar-btn"
          onClick={() => onOpenUser(post.author.handle)}
          aria-label={`Open ${post.author.name}`}
        >
          <Avatar user={post.author} />
        </button>
        <div className="post-meta">
          <button className="post-author" onClick={() => onOpenUser(post.author.handle)}>
            {post.author.name}
          </button>
          <div className="post-sub">
            <span>@{post.author.handle}</span>
            <span className="dot">·</span>
            <time title={fullDate(post.at)}>{timeAgo(post.at)}</time>
            {post.edited > 0 ? <span className="tag">edited</span> : null}
          </div>
        </div>
        {post.mine ? (
          <div className="post-tools">
            <Button variant="quiet" size="sm" onClick={() => setEditing(v => !v)}>
              {editing ? 'Cancel' : 'Edit'}
            </Button>
            <Button variant="quiet" size="sm" onClick={remove} disabled={busy}>
              Delete
            </Button>
          </div>
        ) : null}
      </header>

      {editing ? (
        <div className="edit-box">
          <textarea value={text} onChange={e => setText(e.target.value)} rows={3} maxLength={600} />
          <div className="edit-row">
            <span className="counter">{text.length}/600</span>
            <Button size="sm" onClick={saveEdit} disabled={busy || !text.trim()}>
              Save
            </Button>
          </div>
        </div>
      ) : (
        <>
          <p className="post-body">{post.content}</p>
          {post.image > 0 ? (
            <img className="post-img" src={mediaUrl(post.image)} alt="Attached to this post" loading="lazy" />
          ) : null}
        </>
      )}

      <footer className="post-foot">
        <button
          className={`stat-btn${liked ? ' is-on' : ''}`}
          onClick={toggleLike}
          disabled={busy}
          aria-pressed={liked}
          aria-label={liked ? 'Remove like' : 'Like this post'}
        >
          <span className="ico">{liked ? '♥' : '♡'}</span>
          <span className="stat-num">{likes}</span>
        </button>
        <button className="stat-btn" onClick={toggleComments} aria-expanded={open}>
          <span className="ico">◌</span>
          <span className="stat-num">{count}</span>
          <span className="stat-word">comments</span>
        </button>
      </footer>

      {open ? (
        <div className="comments">
          {comments.length === 0 ? <p className="muted small">No comments yet.</p> : null}
          {comments.map(c => (
            <div className="comment" key={c.id}>
              <Avatar user={c.author} size={28} />
              <div className="comment-body">
                <div className="comment-head">
                  <button className="link" onClick={() => onOpenUser(c.author.handle)}>
                    {c.author.name}
                  </button>
                  <span className="muted small">{timeAgo(c.at)}</span>
                  {c.mine ? (
                    <button className="link muted small" onClick={() => removeComment(c.id)}>
                      remove
                    </button>
                  ) : null}
                </div>
                <p>{c.text}</p>
              </div>
            </div>
          ))}
          <div className="comment-form">
            <input
              value={draft}
              onChange={e => setDraft(e.target.value)}
              placeholder={`Reply as ${viewer.name.split(' ')[0]}…`}
              maxLength={280}
              onKeyDown={e => {
                if (e.key === 'Enter') {
                  e.preventDefault();
                  void submitComment();
                }
              }}
            />
            <Button size="sm" onClick={submitComment} disabled={busy || !draft.trim()}>
              Send
            </Button>
          </div>
        </div>
      ) : null}
    </article>
  );
}
