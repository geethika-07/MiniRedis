import { useMemo, useState } from 'react';

// Small native table with click-to-sort column headings.
export default function DataTable({ columns, rows, rowKey = 'key', onRowClick }) {
  const [sort, setSort] = useState({ key: columns[0]?.key, direction: 1 });
  const sorted = useMemo(() => [...rows].sort((a, b) => {
    const left = a[sort.key] ?? '';
    const right = b[sort.key] ?? '';
    return String(left).localeCompare(String(right), undefined, { numeric: true }) * sort.direction;
  }), [rows, sort]);
  const changeSort = (key) => setSort((current) => ({ key, direction: current.key === key ? -current.direction : 1 }));

  return <div className="table-scroll"><table className="data-table"><thead><tr>{columns.map((column) => (
    <th key={column.key} scope="col"><button className="sort-button" onClick={() => changeSort(column.key)}>{column.label}{sort.key === column.key ? (sort.direction === 1 ? ' ↑' : ' ↓') : ''}</button></th>
  ))}</tr></thead><tbody>{sorted.map((row) => <tr key={row[rowKey]} onClick={() => onRowClick?.(row)}>{columns.map((column) => <td key={column.key}>{column.render ? column.render(row) : row[column.key]}</td>)}</tr>)}</tbody></table></div>;
}
