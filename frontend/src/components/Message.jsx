// A polite status region for operation feedback.
export default function Message({ children, tone = 'success' }) {
  return <div className={`message message-${tone}`} role={tone === 'error' ? 'alert' : 'status'}>{children}</div>;
}
