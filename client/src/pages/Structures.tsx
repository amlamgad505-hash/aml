import { useEffect, useState } from 'react';
import { api, errText } from '../api';
import type { Meta } from '../types';
import { Card, Chip, SectionTitle, Spinner, useToast } from '../ui';
import type { PageProps } from '../pageProps';

const FLOW = [
  { step: '1', label: 'React client', detail: 'typed fetch calls to /api/v1/*' },
  { step: '2', label: 'Node edge server', detail: 'serves the bundle, proxies the API' },
  { step: '3', label: 'C++17 core', detail: 'sockets + JSON, no web framework' },
  { step: '4', label: 'Your data structures', detail: 'graph, hash, trie, BST, heap, stack' },
];

export function StructuresPage({ version }: PageProps) {
  const toast = useToast();
  const [meta, setMeta] = useState<Meta | null>(null);

  useEffect(() => {
    let alive = true;
    api
      .meta()
      .then(m => {
        if (alive) setMeta(m);
      })
      .catch(e => {
        if (alive) toast(errText(e), 'err');
      });
    return () => {
      alive = false;
    };
  }, [version, toast]);

  if (!meta) return <Spinner label="Reading core metadata" />;

  return (
    <>
      <Card>
        <SectionTitle hint={`storage: ${meta.storage}`}>How SOCIALY is built</SectionTitle>
        <p className="muted">
          Every feature below is answered by the C++17 data structures from the original assignment.
          The browser never computes the graph, the ranking or the search — it only renders what the
          core returns.
        </p>
        <ol className="flow">
          {FLOW.map(f => (
            <li key={f.step}>
              <span className="flow-step">{f.step}</span>
              <span className="flow-label">{f.label}</span>
              <span className="muted small">{f.detail}</span>
            </li>
          ))}
        </ol>
        <div className="inline-chips">
          <Chip tone={meta.storage === 'postgres' ? 'accent' : 'warm'}>
            {meta.storage === 'postgres' ? 'PostgreSQL persistence on' : 'in-memory persistence'}
          </Chip>
          <Chip>{meta.stats.users} users</Chip>
          <Chip>{meta.stats.friendships} friendships</Chip>
          <Chip>{meta.stats.posts} posts</Chip>
          <Chip>undo depth {meta.undoDepth}</Chip>
        </div>
      </Card>

      <Card>
        <SectionTitle hint="assignment mapping">Data structures in production</SectionTitle>
        <div className="table-wrap">
          <table className="ds-table">
            <thead>
              <tr>
                <th>Structure</th>
                <th>Feature in SOCIALY</th>
                <th>Cost</th>
              </tr>
            </thead>
            <tbody>
              {meta.structures.map(s => (
                <tr key={s.name}>
                  <td className="ds-name">{s.name}</td>
                  <td>{s.feature}</td>
                  <td className="mono small">{s.complexity}</td>
                </tr>
              ))}
            </tbody>
          </table>
        </div>
      </Card>

      <Card>
        <SectionTitle hint="--console">The original program still runs</SectionTitle>
        <p className="muted">
          The untouched console assignment remains in the repository and still builds on its own:
        </p>
        <pre className="code">
{`g++ -std=c++17 -O2 social_network_ds.cpp -o sns
./sns`}
        </pre>
        <p className="muted small">
          The web core compiles the very same file into the server, so the menu demo and SOCIALY share
          one implementation of every data structure.
        </p>
      </Card>
    </>
  );
}
