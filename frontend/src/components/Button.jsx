// Native buttons preserve keyboard and accessibility behavior.
export default function Button({ children, variant = 'primary', ...props }) {
  return <button className={`button button-${variant}`} {...props}>{children}</button>;
}
